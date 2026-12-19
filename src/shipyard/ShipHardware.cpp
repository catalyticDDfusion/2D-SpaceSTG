#include "ShipHardware.h"
#include "ModuleGeometry.h"   // ModuleFootprints（船体甲片按模块占地裁剪）
#include "core/Constants.h"   // Const::PI
#include "core/audio/music.h"
#include "../entities/Missile.h"
#include "../system/fluid/Tank.h"   // TankCapacityKg (储罐容量按几何推导)
#include <cassert>
#include <cstring>
#include <algorithm>   // std::min (Nozzle 尾缘半宽推导)
#include <cmath>       // std::cos/sin (Nozzle 尾缘锚点旋转)

// ════════════════════════════════════════════════════════════
// 选弹 — 候选收集 / 选中定位 / 挑槽（任务 → 槽）
// ════════════════════════════════════════════════════════════
namespace {

// 候选槽 = 弹架下标+槽下标 或 垂发下标+坑位下标，附优先级。
//   magIdx ≥ 0 → 弹架槽（vlsIdx = -1）；magIdx < 0 → 垂发坑位。
struct AmmoCand { int magIdx; int slot; int vlsIdx; int cell; int priority; };

typedef std::vector<ShipHardware::MagazineSlot> MagazineSlots;
typedef std::vector<VlsLauncher> VlsLaunchers;

const MissileAmmoType* candAmmo(const MagazineSlots& mags, const VlsLaunchers& vls,
                                const AmmoCand& c) {
    if (c.magIdx >= 0)
        return mags[static_cast<size_t>(c.magIdx)].mag.getSlotAmmo(c.slot);
    return vls[static_cast<size_t>(c.vlsIdx)].cellAmmo(c.cell);
}

// 一次发射要消耗的发数：弹架槽按 ammoPerShot 折算；垂发 1 坑位 1 发。
int candNeed(const MagazineSlots& mags, const VlsLaunchers& vls, const AmmoCand& c,
             int minNeed) {
    if (c.magIdx < 0) return std::max(minNeed, 1);
    const MissileAmmoType* a = mags[static_cast<size_t>(c.magIdx)].mag.getSlotAmmo(c.slot);
    const int per = (a && a->ammoPerShot > 0) ? a->ammoPerShot : 1;
    return std::max(minNeed, per);
}

bool candUsable(const MagazineSlots& mags, const VlsLaunchers& vls, const AmmoCand& c,
                int need) {
    if (c.magIdx >= 0)
        return mags[static_cast<size_t>(c.magIdx)].mag.canSpendAt(c.slot,
                                                                 candNeed(mags, vls, c, need));
    const VlsLauncher& v = vls[static_cast<size_t>(c.vlsIdx)];
    const MissileAmmoType* a = v.cellAmmo(c.cell);
    return v.isAlive() && a && a->id && v.totalOf(a->id) > 0 && v.findCell(a->id) >= 0;
}

// 收集"声明了 mission 的弹"，按 priority 降序（stable_sort 保证同分保持 弹架序×槽序）。
std::vector<AmmoCand> collectCandidates(const MagazineSlots& mags, const VlsLaunchers& vls,
                                        Mission mission) {
    std::vector<AmmoCand> cands;
    for (int mi = 0; mi < static_cast<int>(mags.size()); ++mi) {
        const MissileMagazine& mag = mags[static_cast<size_t>(mi)].mag;
        for (int i = 0; i < mag.getSlotCount(); ++i) {
            const MissileAmmoType* a = mag.getSlotAmmo(i);
            if (!a) continue;
            const int p = a->priorityOf(mission);
            if (p > 0) cands.push_back({mi, i, -1, -1, p});
        }
    }
    for (int vi = 0; vi < static_cast<int>(vls.size()); ++vi) {
        const VlsLauncher& v = vls[static_cast<size_t>(vi)];
        const char* seen[64] = {};
        int seenN = 0;
        for (int i = 0; i < v.cellCount(); ++i) {
            const MissileAmmoType* a = v.cellAmmo(i);
            const int p = (v.cell(i).count > 0 && a) ? a->priorityOf(mission) : 0;
            if (p <= 0 || !a->id) continue;
            bool dup = false;   // 同发射器同弹种只留一个候选（坑位由发射器自己取第一个）
            for (int k = 0; k < seenN; ++k)
                if (seen[k] && std::strcmp(seen[k], a->id) == 0) { dup = true; break; }
            if (dup) continue;
            if (seenN < 64) seen[seenN++] = a->id;
            cands.push_back({-1, -1, vi, i, p});
        }
    }
    std::stable_sort(cands.begin(), cands.end(),
                     [](const AmmoCand& x, const AmmoCand& y) { return x.priority > y.priority; });
    return cands;
}

int selectedIndex(const std::vector<AmmoCand>& cands, const MagazineSlots& mags,
                  const VlsLaunchers& vls, const char* selectedId) {
    if (!selectedId) return -1;
    for (int k = 0; k < static_cast<int>(cands.size()); ++k) {
        const MissileAmmoType* a = candAmmo(mags, vls, cands[static_cast<size_t>(k)]);
        if (a && a->id && std::strcmp(a->id, selectedId) == 0) return k;
    }
    return -1;
}

int pickCandidateIndex(const std::vector<AmmoCand>& cands, const MagazineSlots& mags,
                       const VlsLaunchers& vls, const char* selectedId, int need, bool strict) {
    const int n = static_cast<int>(cands.size());
    if (n == 0) return -1;
    const int cur = selectedIndex(cands, mags, vls, selectedId);
    if (strict) {
        if (cur < 0) return -1;
        return candUsable(mags, vls, cands[static_cast<size_t>(cur)], need) ? cur : -1;
    }
    const int start = (cur >= 0) ? cur : 0;
    for (int k = 0; k < n; ++k) {
        const int idx = (start + k) % n;
        if (candUsable(mags, vls, cands[static_cast<size_t>(idx)], need)) return idx;
    }
    return -1;
}

const char* topUsableCandidateId(const MagazineSlots& mags, const VlsLaunchers& vls,
                                 Mission mission) {
    const std::vector<AmmoCand> cands = collectCandidates(mags, vls, mission);
    for (const AmmoCand& c : cands) {
        if (!candUsable(mags, vls, c, 1)) continue;
        const MissileAmmoType* a = candAmmo(mags, vls, c);
        return a ? a->id : nullptr;
    }
    return nullptr;
}

}  // namespace

// ════════════════════════════════════════════════════════════
// 待发架扫描辅助
// ════════════════════════════════════════════════════════════
namespace {

WeaponGroup groupOfMission(Mission mission) {
    return (mission == Mission::AntiMissile) ? WeaponGroup::Interceptor
                                             : WeaponGroup::AntiShip;
}

Missile* findLiveMissile(std::list<Missile>& missiles, unsigned long long id) {
    if (id == 0) return nullptr;
    for (auto& m : missiles)
        if (m.getId() == id && !m.isDead()) return &m;
    return nullptr;
}

const Missile* findLiveMissile(const std::list<Missile>& missiles, unsigned long long id) {
    if (id == 0) return nullptr;
    for (const auto& m : missiles)
        if (m.getId() == id && !m.isDead()) return &m;
    return nullptr;
}

// 请求目标仍有效：拦截单按稳定 ID 查在飞导弹，反舰单看目标指针，驾束核弹看指向源。
bool targetAlive(const LaunchCommand& c, const std::list<Missile>& missiles) {
    if (c.targetId != 0) return findLiveMissile(missiles, c.targetId) != nullptr;
    if (c.target) return !c.target->isDead();
    return c.aimSource != nullptr;
}

}  // namespace

static int RackExpandedCount(const ShipModule& m) {
    return (m.role == ModuleRole::Tank) ? std::clamp(m.tank.rack, 1, kTankRackMax) : 1;
}

// ── 对称镜像：位置/朝向关于 x=0 反射；射界取反并交换 ──
static void MirrorModuleInPlace(ShipModule& m) {
    m.geom.cx = -m.geom.cx;
    m.geom.rotation_deg = -m.geom.rotation_deg;
    m.mirror = false;   // 展开表里的实例不再参与二次展开
    auto mirrorArc = [](float& s, float& e) {
        const float s0 = s, e0 = e;
        s = -e0;
        e = -s0;
    };
    switch (m.role) {
    case ModuleRole::Gun:          mirrorArc(m.gun.firingArcStart_deg, m.gun.firingArcEnd_deg); break;
    case ModuleRole::Ciws:         mirrorArc(m.ciws.firingArcStart_deg, m.ciws.firingArcEnd_deg); break;
    case ModuleRole::RailLauncher: mirrorArc(m.rail.firingArcStart_deg, m.rail.firingArcEnd_deg); break;
    default: break;
    }
}

// 一个源模块在展开表里占几个 id：储罐 rack × 对称 2。
static int ExpandedModuleCount(const ShipModule& m) {
    return RackExpandedCount(m) * (m.mirror ? 2 : 1);
}

// ★ 装甲几何与硬件装配必须用同一份展开表：两侧的下标都是装甲模块 id。
//   先按 rack 展开储罐，再按 mirror 追加镜像实例（源之后紧邻）。
//   整排中心 = mount 的 (cx,cy)（底部中心/锚点）；第 i 个罐沿局部 x 偏移
//   (i−(N−1)/2)·罐心间距，罐心间距 = 单罐宽 + kTankRackGap_m（相邻两罐留 5 cm 间隙）。
void ShipHardware::ExpandModules(const std::vector<ShipModule>& in,
                                 std::vector<ShipModule>& out,
                                 std::vector<int>* sourceIndex,
                                 std::vector<int>* mirrorFlags) {
    out.clear();
    if (sourceIndex) sourceIndex->clear();
    if (mirrorFlags) mirrorFlags->clear();
    for (int si = 0; si < static_cast<int>(in.size()); ++si) {
        const ShipModule& m = in[static_cast<size_t>(si)];
        const int n = RackExpandedCount(m);
        const float fac   = RackVoidFactor(n);
        const float pitch = m.geom.hw * 2.f + kTankRackGap_m;   // 罐心间距
        const float rot = m.geom.rotation_deg * Const::PI / 180.f;
        const float cr  = std::cos(rot), sr = std::sin(rot);
        for (int i = 0; i < n; ++i) {
            ShipModule t = m;
            if (n > 1) {
                const float d = (static_cast<float>(i) - (n - 1) * 0.5f) * pitch;
                t.geom.cx = m.geom.cx + d * cr;
                t.geom.cy = m.geom.cy + d * sr;
                t.tank.voidFactor = fac;      // 虚空容积系数：排内每个罐各一份
            }
            out.push_back(t);
            if (sourceIndex) sourceIndex->push_back(si);
            if (mirrorFlags) mirrorFlags->push_back(0);
            if (m.mirror) {
                ShipModule mt = t;
                MirrorModuleInPlace(mt);
                out.push_back(std::move(mt));
                if (sourceIndex) sourceIndex->push_back(si);
                if (mirrorFlags) mirrorFlags->push_back(1);
            }
        }
    }
}

void ShipHardware::ExpandedModuleRange(const ShipConfig& cfg, int mi, int& start, int& count) {
    start = 0;
    count = 1;
    if (mi < 0 || mi >= static_cast<int>(cfg.modules.size())) return;
    for (int i = 0; i < mi; ++i) start += ExpandedModuleCount(cfg.modules[i]);
    count = ExpandedModuleCount(cfg.modules[mi]);
}


void ShipHardware::BuildArmorGeometry(ArmorSystem& armor, const ShipConfig& cfg) {
    armor.SetBlockWidth(kBlockW_m);
    armor.SetSegmentLen(kSegLen_m);
    armor.SetOuterLayer(cfg.outerLayer);
    if (!cfg.hullOutline.edges.empty()) {
        armor.SetOuterOutline(cfg.hullOutline);
    } else if (cfg.outerLayer >= 0 && cfg.outerLayer < static_cast<int>(cfg.layers.size())) {
        // 旧文件/未生成轮廓：从选定外层甲片的节点对派生一次（仍不受模块裁剪影响）。
        HullOutline derived;
        for (const auto& p : cfg.layers[static_cast<size_t>(cfg.outerLayer)].plates) {
            if (!HullPlateMirrorable(p)) continue;
            derived.edges.push_back({p.a, p.b});
        }
        armor.SetOuterOutline(std::move(derived));
    } else {
        armor.SetOuterOutline({});
    }

    // 模块先展开 → 占地多边形（本体 + 可选附带结构）；船体甲片落在其中的部分整体剔除。
    std::vector<ShipModule> mods;
    ExpandModules(cfg.modules, mods);
    std::vector<std::vector<sf::Vector2f>> clipPolys;
    for (const auto& m : mods) {
        auto fps = ModuleFootprints(m.geom);
        for (auto& f : fps) clipPolys.push_back(std::move(f));
    }

    // ★ 装配不变量: 装甲层 id = cfg.layers 下标 (按序 AddLayer, 无过滤/重排)。
    //   编辑器选中层高亮(m_selLayers 存 cfg 下标)与运行时装甲板 layerId 依赖此一一对应。
    for (size_t li = 0; li < cfg.layers.size(); ++li) {
        const auto& layer = cfg.layers[li];
        armor.AddLayer(layer.material, layer.thickness_m);
        if (!layer.plates.empty()) {
            armor.BuildPlates(static_cast<int>(li), layer.plates,
                              clipPolys.empty() ? nullptr : &clipPolys);
        }
    }
    armor.SetReflective(cfg.isReflective);
    // 模块几何：顺序 = 展开后顺序 → 装甲模块索引与装配 moduleId 对齐
    std::vector<ModuleSpec> specs;
    specs.reserve(mods.size());
    for (const auto& m : mods) specs.push_back(m.geom);
    if (!specs.empty()) armor.BuildModules(specs);
}


float ShipHardware::ModuleHalfWidthAt(const ModuleSpec& g, bool atNegY) {
    switch (g.shape) {
        case ModuleShape::Rect: return g.hw;
        case ModuleShape::Trap: return atNegY ? g.hw
                                              : ((g.bottomHW > 0.f) ? g.bottomHW : g.hw);
        case ModuleShape::Oct:  return std::min(g.hw, g.hh) * 0.41421356f;
    }
    return 0.f;
}

sf::Vector2f ShipHardware::RailLocalRoot(const ModuleSpec& g) {
    // 根部 = 顶边中心向模块中心移上顶半长；已随安装角旋转（见 Build 的导轨装配）。
    const float topHalf = ModuleHalfWidthAt(g, true);
    const float relY    = -2.f * g.hh + topHalf;
    const float rot     = g.rotation_deg * (Const::PI / 180.f);
    return { g.cx - relY * std::sin(rot), g.cy + relY * std::cos(rot) };
}

bool ShipHardware::BuildPreviewBarrel(const ShipModule& m, const ArmorSystem& armor,
                                      int moduleId, BarrelRenderInfo& out) {
    float len = 0.f, half = 0.f;
    switch (m.role) {
    case ModuleRole::Gun:          len = m.gun.barrelLength_m; half = m.gun.barrelRadius_m; break;
    case ModuleRole::Ciws:         len = m.ciws.barrelLength_m; half = m.ciws.barrelRadius_m; break;
    case ModuleRole::RailLauncher: len = m.rail.railLength_m;  half = m.rail.railHalfWidth_m; break;
    default: return false;
    }
    if (len <= 0.f || half <= 0.f) return false;

    const float rot = m.geom.rotation_deg * (Const::PI / 180.f);
    out.dir         = {std::cos(rot), std::sin(rot)};
    out.length_m    = len;
    out.halfWidth_m = half;
    out.moduleId    = moduleId;
    out.alive       = true;

    if (m.role == ModuleRole::RailLauncher) {
        out.root     = armor.LocalToWorld(RailLocalRoot(m.geom));
        out.centered = true;    // 导轨矩形以挂架点为几何中心
    } else {
        out.root     = armor.GetModuleWorldCenter(moduleId);   // 炮塔/CIWS 挂架点 = 模块中心
        out.centered = false;
    }
    return true;
}

void ShipHardware::Build(ShipHardware& out, ArmorSystem& armor,
                         const ShipConfig& cfg, int ownerType) {
    out.guns.clear(); out.ciws.clear();
    out.launchers.clear(); out.magazines.clear();
    out.railLaunchers.clear(); out.railQueue.clear();
    out.vlsLaunchers.clear();
    out.tankSlots.clear();
    out.rcsNozzles.clear(); out.hasRcs = false;
    out.hasEngine = false; out.engineModuleId = -1; out.nozzleModuleId = -1;
    out.nozzlePivotLocal = {0.f, 0.f};
    out.engine = EngineDef{};
    out.installedCaps = DeriveInstalled(cfg);

    BuildArmorGeometry(armor, cfg);

    {
        const int health = (ownerType == 0) ? 1 : 10;
        for (auto& p : armor.GetPlates()) {
            p.collisionHealth    = health;
            p.collisionHealthMax = health;
        }
    }

    // ── 子系统装配 ──
    // ★ 遍历展开表（储罐组 → N 个独立罐）：下标 i = 装甲模块 id，
    //   必须与 BuildArmorGeometry 同序 —— 两处都走 ExpandModules。
    std::vector<ShipModule> mods;
    std::vector<int> mirrorFlags;
    ExpandModules(cfg.modules, mods, nullptr, &mirrorFlags);

    // 保留展开期的对称信息：源后紧跟镜像 ⇒ 镜像 pairId = 前一个实例。
    std::vector<int> pairIds(mods.size());
    for (int i = 0; i < static_cast<int>(mods.size()); ++i) {
        pairIds[static_cast<size_t>(i)] = (mirrorFlags[static_cast<size_t>(i)] != 0) ? i - 1 : i;
    }

    for (int i = 0; i < static_cast<int>(mods.size()); ++i) {
        const auto& m = mods[i];

        switch (m.role) {
        case ModuleRole::Gun: {
            Gun g(m.gun.cooldown_s, ownerType, m.gun.slots);
            Gun::BarrelDef bd;
            bd.mountRotation_deg = m.geom.rotation_deg;      // 射界零点 = 炮台安装朝向
            bd.rotSpeed_dps      = m.gun.rotSpeed_dps;
            bd.length_m          = m.gun.barrelLength_m;
            bd.radius_m          = m.gun.barrelRadius_m;
            bd.arcStart_deg      = m.gun.firingArcStart_deg;
            bd.arcEnd_deg        = m.gun.firingArcEnd_deg;
            g.configureBarrel(bd);
            g.bindModule(&armor, i);
            out.guns.push_back(g);
            break;
        }
        case ModuleRole::Ciws: {
            Ciws c(m.ciws.ammo, m.ciws.capacity, m.ciws.cooldown_s,
                   ownerType, m.ciws.closingTime_s);
            Gun::BarrelDef bd;
            bd.mountRotation_deg = m.geom.rotation_deg;      // 射界零点 = 炮台安装朝向
            bd.rotSpeed_dps      = m.ciws.rotSpeed_dps;
            bd.length_m          = m.ciws.barrelLength_m;
            bd.radius_m          = m.ciws.barrelRadius_m;
            bd.arcStart_deg      = m.ciws.firingArcStart_deg;
            bd.arcEnd_deg        = m.ciws.firingArcEnd_deg;
            c.configureBarrel(bd);
            c.bindModule(&armor, i);
            out.ciws.push_back(c);
            break;
        }
        case ModuleRole::Launcher: {
            out.launchers.emplace_back(m.launcher.cooldown_s, ownerType);
            out.launchers.back().bindModule(&armor, i);
            break;
        }
        case ModuleRole::RailLauncher: {
            RailLauncher::Config rc;
            rc.ammo           = &m.rail.ammo;
            rc.cooldown_s     = m.rail.cooldown_s;
            rc.launchSpeed_mps = m.rail.launchSpeed_mps;
            rc.reloadTime_s   = m.rail.reloadTime_s;
            rc.reloads        = m.rail.reloads;
            rc.tubesAcross    = m.rail.tubesAcross;
            rc.rows           = m.rail.rows;
            rc.railLength_m   = m.rail.railLength_m;
            rc.railHalfWidth_m = m.rail.railHalfWidth_m;
            // 根部 = 顶半长中心；与编辑器预览共用同一公式
            rc.localRoot = RailLocalRoot(m.geom);
            rc.mount.mountRotation_deg = m.geom.rotation_deg;
            rc.mount.rotSpeed_dps      = m.rail.rotSpeed_dps;
            rc.mount.length_m          = m.rail.railLength_m;
            rc.mount.radius_m          = m.rail.railHalfWidth_m;
            rc.mount.arcStart_deg      = m.rail.firingArcStart_deg;
            rc.mount.arcEnd_deg        = m.rail.firingArcEnd_deg;
            out.railLaunchers.emplace_back(rc, ownerType);
            out.railLaunchers.back().bindModule(&armor, i);
            break;
        }
        case ModuleRole::VerticalLauncher: {
            VlsLauncher::Config vc;
            vc.def          = m.vls;              // 装填表随定义/挂载覆盖带入
            vc.ownerType    = ownerType;
            vc.localRoot    = sf::Vector2f{m.geom.cx, m.geom.cy};   // 发射面中心 = 模块锚点
            vc.rotation_deg = m.geom.rotation_deg;
            out.vlsLaunchers.emplace_back(vc); // 构造期按装填表重排坑位布局
            out.vlsLaunchers.back().bindModule(&armor, i);
            break;
        }
        case ModuleRole::Magazine: {
            MagazineSlot slot;
            slot.canBeamRiding = m.magazine.canBeamRiding;
            slot.moduleId     = i;

            // 逐槽装配：从配置槽拷贝弹种 → addSlot
            for (const auto& cs : m.magazine.slots) {
                MissileAmmoType resolved = cs.ammo;      // 弹种拷贝（含 id 与弹头名）
                slot.mag.addSlot(resolved, cs.count);
            }
            slot.mag.bindModule(&armor, i);
            out.magazines.push_back(std::move(slot));
            break;
        }
        case ModuleRole::Tank: {
            // 燃料质心 = 储罐几何中心 = 锚点 + R(0,−hh)
            const float trot = m.geom.rotation_deg * Const::PI / 180.f;
            const sf::Vector2f tankCenter{ m.geom.cx + m.geom.hh * std::sin(trot),
                                           m.geom.cy - m.geom.hh * std::cos(trot) };
            TankSlot slot{ m.tank, i, tankCenter };
            // 容量 = 单罐几何容量 × 虚空容积系数（并排罐组的容积补偿）
            slot.def.capacity_kg = TankCapacityKg(m.geom.hw, m.geom.hh, slot.def.fluid)
                                 * slot.def.voidFactor;
            out.tankSlots.push_back(slot);
            break;
        }
        case ModuleRole::Engine:
            assert(!out.hasEngine);
            out.hasEngine      = true;
            out.engineModuleId = i;
            out.engine         = m.engine;
            out.engine.reactorVolume_m3 = ReactorVolumeM3(m.geom.hw);
            break;
        case ModuleRole::Nozzle: {
            out.nozzleModuleId = i;
            const ModuleSpec& g = m.geom;
            float rotRad = g.rotation_deg * Const::PI / 180.f;
            float cosR = std::cos(rotRad), sinR = std::sin(rotRad);
            // 锚点 = 底边中心 = 局部 +y 边 (舰尾向)；轴向 Rot(rotRad)·(0,1)
            out.nozzleTailLocal = { g.cx, g.cy };
            out.nozzleTailAxis  = { -sinR, cosR };
            // 矢量摆动枢轴 = 顶边中点（局部 −y 边）= 锚点 + Rot(rotRad)·(0,−2hh)
            out.nozzlePivotLocal = { g.cx + 2.f * g.hh * sinR,
                                     g.cy - 2.f * g.hh * cosR };
            out.nozzleTailHalfWidth = ModuleHalfWidthAt(g, /*atNegY=*/false);
            break;
        }
        case ModuleRole::Rcs: {
            // 按 nozzleCount 展开成 1/2/3 个喷口。
            // ★ 朝向基准 = 模块局部 −y（与 Nozzle 的 +y 相反）：rotation≈±90 时轴向喷口朝外侧。
            // ★ 喷流起点 = 对应边的中点（−y/−x/+x 边），随 rotation 绕模块中心旋转。
            out.hasRcs = true;
            float angles[3];
            const int n = RcsNozzleAngles_deg(m.rcs.nozzleCount, angles);
            const float rot = m.geom.rotation_deg * Const::PI / 180.f;
            const float cr = std::cos(rot), sr = std::sin(rot);
            const float sideHW = (m.geom.hw + ((m.geom.bottomHW > 0.f) ? m.geom.bottomHW
                                                                       : m.geom.hw)) * 0.5f;
            // 几何中心 = 锚点 + R(0,−hh)；喷口边中点相对几何中心给出。
            const sf::Vector2f gc{ m.geom.cx + m.geom.hh * sr,
                                   m.geom.cy - m.geom.hh * cr };
            for (int k = 0; k < n; ++k) {
                const float a = (m.geom.rotation_deg + angles[k]) * Const::PI / 180.f;
                // 边中点（相对模块中心，未旋转）：0 → −y 边；−90 → −x 边；+90 → +x 边
                const sf::Vector2f e = (angles[k] < 0.f) ? sf::Vector2f{ -sideHW, 0.f }
                                     : (angles[k] > 0.f) ? sf::Vector2f{  sideHW, 0.f }
                                                         : sf::Vector2f{ 0.f, -m.geom.hh };
                const sf::Vector2f p{ gc.x + e.x * cr - e.y * sr,
                                      gc.y + e.x * sr + e.y * cr };
                out.rcsNozzles.push_back({ i, p,
                                           { std::sin(a), -std::cos(a) },
                                           m.rcs.thrustPerNozzle_N,
                                           m.rcs.exhaustVelocity_mps,
                                           ModuleHalfWidthAt(m.geom, /*atNegY=*/true),
                                           m.rcs.fluid });
            }
            break;
        }
        default:   // Hull / 未知角色：仅装甲几何，无子系统
            break;
        }
    }

    out.m_asmSelectedId         = topUsableCandidateId(out.magazines, out.vlsLaunchers,
                                                       Mission::AntiShip);
    out.m_interceptorSelectedId = topUsableCandidateId(out.magazines, out.vlsLaunchers,
                                                       Mission::AntiMissile);

    // 斜发分组：一组 = 一个对称对（pairId），与 HUD 的组 / 行结构一一对应。
    out.railGroups.clear();
    out.railGroupOfLauncher.assign(out.railLaunchers.size(), -1);
    for (int i = 0; i < static_cast<int>(out.railLaunchers.size()); ++i) {
        const int moduleId = out.railLaunchers[static_cast<size_t>(i)].boundModuleId();
        int pairId = moduleId;
        if (moduleId >= 0 && moduleId < static_cast<int>(pairIds.size()))
            pairId = pairIds[static_cast<size_t>(moduleId)];

        int group = -1;
        for (int g = 0; g < static_cast<int>(out.railGroups.size()); ++g)
            if (out.railGroups[static_cast<size_t>(g)].pairId == pairId) { group = g; break; }

        if (group < 0) {
            RailGroup rg;
            rg.pairId = pairId;
            if (const ModuleDef* def = armor.GetModuleDef(moduleId))
                rg.name = def->name.c_str();
            out.railGroups.push_back(rg);
            group = static_cast<int>(out.railGroups.size()) - 1;
        }
        out.railGroupOfLauncher[static_cast<size_t>(i)] = group;
    }
}

bool ShipHardware::setRailGroupEnabled(int group, bool enabled) {
    if (group < 0 || group >= railGroupCount()) return false;
    railGroups[static_cast<size_t>(group)].enabled = enabled;
    return true;
}


ShipCapabilities ShipHardware::DeriveInstalled(const ShipConfig& cfg) {
    ShipCapabilities caps;
    for (const auto& m : cfg.modules) {
        switch (m.role) {
        case ModuleRole::Gun:      caps.canFireGun = true; break;
        case ModuleRole::Launcher: caps.canLaunchMissile = true; break;
        case ModuleRole::VerticalLauncher: caps.canLaunchMissile = true; break;
        case ModuleRole::Engine:
            caps.canThrust = (m.engine.type != EngineDef::Type::None);
            caps.canAfterburner = (m.engine.type == EngineDef::Type::Fusion);
            break;
        default: break;
        }
    }
    // ── 反舰导弹能力：取所有弹架/垂发装填里声明了 AntiShip 的弹种，Δv / 动力段取最大 ──
    // Δv = Ve·ln(m0/mf)；动力段 = 推进剂 / (推力/Ve)。供发射决策估"追不追得上"。
    auto considerAmmo = [&](const MissileAmmoType& a) {
        if (!a.hasRole(Mission::AntiShip)) return;
        const float dry  = a.dryMass_kg;
        const float prop = a.propellantMass_kg;
        if (dry > 1e-3f && prop > 0.f)
            caps.missileDeltaV_mps = std::max(caps.missileDeltaV_mps,
                a.exhaustVelocity_mps * std::log((dry + prop) / dry));
        const float mdot = (a.exhaustVelocity_mps > 1e-3f)
                         ? (a.thrust_N / a.exhaustVelocity_mps) : 0.f;
        if (mdot > 1e-3f)
            caps.missileBurnTime_s = std::max(caps.missileBurnTime_s, prop / mdot);
    };
    for (const auto& m : cfg.modules) {
        if (m.role == ModuleRole::Magazine) {
            for (const auto& slot : m.magazine.slots) considerAmmo(slot.ammo);
        } else if (m.role == ModuleRole::VerticalLauncher) {
            for (const auto& slot : m.vls.load) considerAmmo(slot.ammo);
        }
    }

    return caps;
}


const EngineDef* ShipHardware::FindEngine(const ShipConfig& cfg) {
    for (const auto& m : cfg.modules)
        if (m.role == ModuleRole::Engine) return &m.engine;
    return nullptr;
}


void ShipHardware::collectBarrels(std::vector<BarrelRenderInfo>& out,
                                  sf::Vector2f hullFallback,
                                  float shipWorldAngle_deg) const {
    const float shipAng = shipWorldAngle_deg * Const::PI / 180.f;   // 船头世界角(rad)

    for (const auto& g : guns) {
        BarrelRenderInfo b;
        b.root        = g.mountPoint(hullFallback);
        b.dir         = g.barrelWorldDir(shipAng);
        b.length_m    = g.barrel().length_m;
        b.halfWidth_m = g.barrel().radius_m;
        b.moduleId    = g.boundModuleId();
        b.alive       = g.isAlive();
        out.push_back(b);
    }
    for (const auto& c : ciws) {
        BarrelRenderInfo b;
        b.root        = c.mountCenter(hullFallback);   // CIWS 内部 Gun 未绑模块 → 根取模块中心
        b.dir         = c.getGun().barrelWorldDir(shipAng);
        b.length_m    = c.getGun().barrel().length_m;
        b.halfWidth_m = c.getGun().barrel().radius_m;
        b.moduleId    = c.boundModuleId();
        b.alive       = c.isAlive();
        out.push_back(b);
    }
    for (const auto& r : railLaunchers) {
        BarrelRenderInfo b;
        b.root        = r.mountPoint(hullFallback);
        b.dir         = r.railWorldDir(shipAng);
        b.length_m    = r.railLength_m();
        b.halfWidth_m = r.railHalfWidth_m();
        b.moduleId    = r.boundModuleId();
        b.alive       = r.isAlive();
        b.centered    = true;   // 斜发矩形以模块中心为几何中心
        out.push_back(b);
    }
}

// V 键驾束核弹的弹种：优先弹架槽，其次垂发坑位；只认【核弹头】弹种。
const MissileAmmoType* ShipHardware::findNukeAmmo() const {
    auto isNuke = [](const MissileAmmoType* a) {
        const WarheadDef* w = a ? a->warhead() : nullptr;
        return w && w->kind == WarheadDef::Kind::Nuclear;
    };
    for (const auto& ms : magazines) {
        if (!ms.mag.isAlive()) continue;
        for (int i = 0; i < ms.mag.getSlotCount(); ++i) {
            if (ms.mag.getSlotCount(i) <= 0) continue;
            const MissileAmmoType* a = ms.mag.getSlotAmmo(i);
            if (isNuke(a)) return a;
        }
    }
    for (const auto& v : vlsLaunchers) {
        if (!v.isAlive()) continue;
        for (int i = 0; i < v.cellCount(); ++i) {
            if (v.cell(i).count <= 0) continue;
            const MissileAmmoType* a = v.cellAmmo(i);
            if (isNuke(a)) return a;
        }
    }
    return nullptr;
}

int ShipHardware::availableShots(const char* missileId) const {
    if (!missileId) return 0;
    int shots = 0;
    for (const auto& ms : magazines) {
        if (!ms.mag.isAlive()) continue;
        for (int i = 0; i < ms.mag.getSlotCount(); ++i) {
            const MissileAmmoType* a = ms.mag.getSlotAmmo(i);
            if (!a || !a->id || std::strcmp(a->id, missileId) != 0) continue;
            const int per = (a->ammoPerShot > 0) ? a->ammoPerShot : 1;
            shots += ms.mag.getSlotCount(i) / per;
        }
    }
    for (const auto& v : vlsLaunchers) {   // 垂发：1 坑位 1 发
        if (!v.isAlive()) continue;
        shots += v.totalOf(missileId);
    }
    return shots;
}

bool ShipHardware::canLaunchType(const char* missileId, Mission mission) const {
    if (!missileId) return false;
    for (const auto& l : launchers)
        if (l.isAlive() && l.accepts(mission, missileId)) return true;
    for (const auto& v : vlsLaunchers)   // 垂发是通用发射平台（弹种由坑位决定）
        if (v.isAlive()) return true;
    return false;
}

int ShipHardware::findSlotForShot(const char* missileId, MissileMagazine** outMag,
                                  int* outNeed) {
    if (!missileId) return -1;
    for (auto& ms : magazines) {
        if (!ms.mag.isAlive()) continue;
        for (int i = 0; i < ms.mag.getSlotCount(); ++i) {
            const MissileAmmoType* a = ms.mag.getSlotAmmo(i);
            if (!a || !a->id || std::strcmp(a->id, missileId) != 0) continue;
            const int need = (a->ammoPerShot > 0) ? a->ammoPerShot : 1;
            if (!ms.mag.canSpendAt(i, need)) continue;
            if (outMag) *outMag = &ms.mag;
            if (outNeed) *outNeed = need;
            return i;
        }
    }
    return -1;
}


bool ShipHardware::pickAmmo(Mission mission, int need, AmmoPick* out) const {
    if (out) *out = AmmoPick{};
    const WeaponGroup g = groupOfMission(mission);
    const EngageMode  m = modeOf(g);
    if (m == EngageMode::Off) return false;

    const char* selId = (mission == Mission::AntiMissile) ? m_interceptorSelectedId
                                                          : m_asmSelectedId;
    const std::vector<AmmoCand> cands = collectCandidates(magazines, vlsLaunchers, mission);
    const int k = pickCandidateIndex(cands, magazines, vlsLaunchers, selId, need,
                                     /*strict=*/m == EngageMode::Manual);
    if (k < 0) return false;
    const AmmoCand& c = cands[static_cast<size_t>(k)];
    if (out) {
        out->ammo    = candAmmo(magazines, vlsLaunchers, c);
        out->magIdx  = c.magIdx;
        out->magSlot = c.slot;
    }
    return true;
}

const MissileAmmoType* ShipHardware::selectedAmmo(Mission mission) const {
    const std::vector<AmmoCand> cands = collectCandidates(magazines, vlsLaunchers, mission);
    if (cands.empty()) return nullptr;
    const char* selId = (mission == Mission::AntiMissile) ? m_interceptorSelectedId
                                                          : m_asmSelectedId;
    const int cur = selectedIndex(cands, magazines, vlsLaunchers, selId);
    const int k = (cur >= 0) ? cur : 0;   // 未点名 → 优先级最高那枚
    return candAmmo(magazines, vlsLaunchers, cands[static_cast<size_t>(k)]);
}

void ShipHardware::selectAmmo(Mission mission, const char* id) {
    const std::vector<AmmoCand> cands = collectCandidates(magazines, vlsLaunchers, mission);
    const int cur = selectedIndex(cands, magazines, vlsLaunchers, id);
    if (cur < 0) return;   // 不是该任务候选 → 忽略
    const AmmoCand& c = cands[static_cast<size_t>(cur)];
    if (!candUsable(magazines, vlsLaunchers, c, 1)) return;
    const MissileAmmoType* a = candAmmo(magazines, vlsLaunchers, c);
    const char* chosen = a ? a->id : nullptr;
    if (mission == Mission::AntiMissile) m_interceptorSelectedId = chosen;
    else                                 m_asmSelectedId         = chosen;
}

void ShipHardware::selectAsmAmmo(const char* id)         { selectAmmo(Mission::AntiShip, id); }
void ShipHardware::selectInterceptorAmmo(const char* id) { selectAmmo(Mission::AntiMissile, id); }

bool ShipHardware::cycleAmmo(Mission mission) {
    const std::vector<AmmoCand> cands = collectCandidates(magazines, vlsLaunchers, mission);
    std::vector<const char*> usableIds;
    for (const AmmoCand& c : cands) {
        if (!candUsable(magazines, vlsLaunchers, c, 1)) continue;
        const MissileAmmoType* a = candAmmo(magazines, vlsLaunchers, c);
        if (!a || !a->id) continue;
        bool seen = false;
        for (const char* id : usableIds) {
            if (id && std::strcmp(id, a->id) == 0) { seen = true; break; }
        }
        if (!seen) usableIds.push_back(a->id);
    }
    if (usableIds.empty()) return false;

    const MissileAmmoType* current = selectedAmmo(mission);
    const char* currentId = current ? current->id : nullptr;
    int currentPos = -1;
    if (currentId) {
        for (int i = 0; i < static_cast<int>(usableIds.size()); ++i) {
            if (std::strcmp(usableIds[static_cast<std::size_t>(i)], currentId) == 0) {
                currentPos = i;
                break;
            }
        }
    }
    const char* nextId = usableIds[static_cast<std::size_t>(
        (currentPos < 0) ? 0 : (currentPos + 1) % static_cast<int>(usableIds.size()))];
    if (currentId && std::strcmp(currentId, nextId) == 0) return false;

    if (mission == Mission::AntiMissile) m_interceptorSelectedId = nextId;
    else                                 m_asmSelectedId         = nextId;
    return true;
}

const Gun* ShipHardware::primaryGun() const {
    for (const auto& g : guns)
        if (g.isAlive()) return &g;
    return guns.empty() ? nullptr : &guns[0];
}


void ShipHardware::updateLaunchers(float dt, sf::Vector2f hostPos, sf::Vector2f hostVel,
                                   std::list<Missile>& missiles,
                                   std::deque<LaunchCommand>& rack) {
    for (auto& tube : launchers) tube.advance(dt);
    for (auto& vls : vlsLaunchers) vls.advance(dt);

    // 垂发按命令选择：比较发射面朝向与目标当前方位（目标位置 - 本舰位置）。
    // 只比较仍有该弹种当前余量的存活发射器；最高分发射器若在冷却则等它。
    for (auto it = rack.begin(); it != rack.end(); ) {
        const LaunchCommand& cmd = *it;
        if (!cmd.missileId
            || modeOf(groupOfMission(cmd.mission)) == EngageMode::Off
            || !targetAlive(cmd, missiles)) {
            ++it;
            continue;
        }

        Body* liveTarget = (cmd.targetId != 0)
                               ? findLiveMissile(missiles, cmd.targetId) : cmd.target;
        sf::Vector2f targetPos{0.f, 0.f};
        bool hasTargetPos = false;
        if (liveTarget) {
            targetPos = liveTarget->getPosition();
            hasTargetPos = true;
        } else if (cmd.aimSource) {
            targetPos = *cmd.aimSource;
            hasTargetPos = true;
        } else if (cmd.aimPoint.x != 0.f || cmd.aimPoint.y != 0.f) {
            targetPos = cmd.aimPoint;
            hasTargetPos = true;
        }
        sf::Vector2f targetDir{0.f, 0.f};
        if (hasTargetPos) {
            const sf::Vector2f toTarget = targetPos - hostPos;
            const float dist2 = toTarget.x * toTarget.x + toTarget.y * toTarget.y;
            if (dist2 > 1e-12f) targetDir = toTarget / std::sqrt(dist2);
        }

        int best = -1;
        float bestDot = -2.f;   // 单位向量点积下限为 -1
        for (int i = 0; i < static_cast<int>(vlsLaunchers.size()); ++i) {
            const VlsLauncher& v = vlsLaunchers[static_cast<size_t>(i)];
            if (!v.isAlive() || !v.hasAmmoFor(cmd.missileId)) continue;
            float dot = 0.f;
            if (hasTargetPos) {
                const sf::Vector2f d = v.launchDirectionWorld();
                dot = d.x * targetDir.x + d.y * targetDir.y;
            }
            if (best < 0 || dot > bestDot) {
                best = i;
                bestDot = dot;
            }
        }
        if (best < 0) { ++it; continue; }   // 没有可用垂发 → 留给水平管后备

        VlsLauncher& chosen = vlsLaunchers[static_cast<size_t>(best)];
        if (!chosen.canFire()) { ++it; continue; }   // 正在冷却：等首选，不换备选
        if (chosen.fire(cmd, liveTarget, hostVel, missiles))
            it = rack.erase(it);
        else
            ++it;
    }
    for (auto& vls : vlsLaunchers) vls.clampTimerIdle();

    // 有存活且仍有该弹种的垂发时，水平管不提前抢走命令（即使垂发正在冷却）。
    auto reservedForVls = [&](const char* missileId) {
        if (!missileId) return false;
        for (const auto& v : vlsLaunchers)
            if (v.isAlive() && v.hasAmmoFor(missileId)) return true;
        return false;
    };

    for (auto& tube : launchers) {
        if (!tube.isAlive()) continue;

        while (tube.getTimer() >= tube.getCooldown()) {
            bool served = false;

            // 逐条读待发架：跳过弹种不符/库存不足/目标失效的条目，打第一条能打的。
            for (auto it = rack.begin(); it != rack.end(); ++it) {
                LaunchCommand& cmd = *it;
                if (!cmd.missileId || !tube.accepts(cmd.mission, cmd.missileId)) continue;
                if (modeOf(groupOfMission(cmd.mission)) == EngageMode::Off) continue;
                if (!targetAlive(cmd, missiles)) continue;
                if (reservedForVls(cmd.missileId)) continue;

                MissileMagazine* mag = nullptr;
                int need = 1;
                const int slot = findSlotForShot(cmd.missileId, &mag, &need);
                if (slot < 0 || !mag) continue;

                const MissileAmmoType* ammo = mag->getSlotAmmo(slot);
                if (!ammo) continue;

                Body* liveTarget = (cmd.targetId != 0)
                                       ? findLiveMissile(missiles, cmd.targetId)
                                       : cmd.target;
                const sf::Vector2f spawn = tube.isModuleBound() ? tube.moduleCenter()
                                                                : hostPos;

                missiles.emplace_back(spawn, hostVel, tube.ownerType(),
                                      liveTarget, *ammo, cmd);
                mag->spendAt(slot, need);

                if (tube.ownerType() == 0)
                    SoundEffectPlayer::getInstance().play("launch", 120.f, 1.f);

                rack.erase(it);
                tube.spendCooldown();
                served = true;
                break;
            }

            if (!served) {
                tube.clampTimerIdle();   // 无可发射条目 → 空闲封顶防静默连发
                break;
            }
        }
    }
}

bool ShipHardware::railUnavailable() const {
    if (railLaunchers.empty()) return true;
    for (const auto& r : railLaunchers)
        if (r.isAlive() && !r.isReloading() && r.rounds() > 0) return false;
    return true;
}

bool ShipHardware::railCanEverFire() const {
    for (const auto& r : railLaunchers)
        if (r.isAlive() && (r.rounds() > 0 || r.isReloading() || r.reloadsLeft() > 0))
            return true;
    return false;
}

void ShipHardware::updateRailLaunchers(float dt, sf::Vector2f hostPos, sf::Vector2f hostVel,
                                       float shipWorldAngleRad, float tolRad,
                                       std::list<Missile>& missiles) {
    const bool modeOff = (modeOf(WeaponGroup::Interceptor) == EngageMode::Off);
    if (modeOff) {
        // 关闭：已接的单退回队列，等重新开启后继续
        for (auto& rl : railLaunchers) {
            if (rl.hasOrder()) {
                railQueue.push_front(rl.order());
                rl.clearOrder();
            }
            rl.update(dt, hostPos, hostVel, shipWorldAngleRad, tolRad, missiles);
        }
        return;
    }

    // 目标已死/已移除的斜发单直接清掉，避免队列里永久堆积
    railQueue.erase(std::remove_if(railQueue.begin(), railQueue.end(),
        [&](const LaunchCommand& c) {
            if (c.targetId == 0) return true;
            for (const auto& m : missiles)
                if (m.getId() == c.targetId && !m.isDead()) return false;
            return true;
        }), railQueue.end());

    for (int i = 0; i < static_cast<int>(railLaunchers.size()); ++i) {
        RailLauncher& rl = railLaunchers[static_cast<size_t>(i)];

        // 组开关关闭：本组不接新单，手上的单退回队列（与整组 Idle 表现一致）
        const int group = (i < static_cast<int>(railGroupOfLauncher.size()))
                              ? railGroupOfLauncher[static_cast<size_t>(i)]
                              : -1;
        if (!railGroupEnabled(group)) {
            if (rl.hasOrder()) {
                railQueue.push_front(rl.order());
                rl.clearOrder();
            }
            rl.update(dt, hostPos, hostVel, shipWorldAngleRad, tolRad, missiles);
            continue;
        }

        if (!rl.hasOrder()) {
            for (auto it = railQueue.begin(); it != railQueue.end(); ++it) {
                if (rl.canTake(*it, shipWorldAngleRad, missiles)) {
                    rl.takeOrder(*it);
                    railQueue.erase(it);
                    break;
                }
            }
        }

        if (rl.update(dt, hostPos, hostVel, shipWorldAngleRad, tolRad, missiles)
            == RailLauncher::Result::Returned) {
            railQueue.push_front(rl.order());
        }
    }
}
