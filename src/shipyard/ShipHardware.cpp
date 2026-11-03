#include "ShipHardware.h"
#include "ModuleGeometry.h"   // ModuleFootprints（船体甲片按模块占地裁剪）
#include "core/Constants.h"   // Const::PI
#include "../world/music.h"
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

// 候选槽 = 弹架下标 + 槽下标 + 优先级。
// ★ 存下标而非指针：同一份收集/排序逻辑既能服务于非 const 的选弹（要改弹量），
//   也能服务于 const 的遥测查询（只读）。
struct AmmoCand { int magIdx; int slot; int priority; };

typedef std::vector<ShipHardware::MagazineSlot> MagazineSlots;

// 收集"声明了 mission 的弹"，按 priority 降序（stable_sort 保证同分保持 弹架序×槽序）。
// 未声明该 Mission 的弹不入选 —— 硬过滤，所以"拦截任务永不选到核弹"不需要任何一条 if。
std::vector<AmmoCand> collectCandidates(const MagazineSlots& mags, Mission mission) {
    std::vector<AmmoCand> cands;
    for (int mi = 0; mi < static_cast<int>(mags.size()); ++mi) {
        const MissileMagazine& mag = mags[static_cast<size_t>(mi)].mag;
        for (int i = 0; i < mag.getSlotCount(); ++i) {
            const MissileAmmoType* a = mag.getSlotAmmo(i);
            if (!a) continue;
            const int p = a->priorityOf(mission);
            if (p > 0) cands.push_back({mi, i, p});
        }
    }
    std::stable_sort(cands.begin(), cands.end(),
                     [](const AmmoCand& x, const AmmoCand& y) { return x.priority > y.priority; });
    return cands;
}

int selectedIndex(const std::vector<AmmoCand>& cands, const MagazineSlots& mags,
                  const char* selectedId) {
    if (!selectedId) return -1;
    for (int k = 0; k < static_cast<int>(cands.size()); ++k) {
        const AmmoCand& c = cands[k];
        const MissileAmmoType* a = mags[static_cast<size_t>(c.magIdx)].mag.getSlotAmmo(c.slot);
        if (a && a->id && std::strcmp(a->id, selectedId) == 0) return k;
    }
    return -1;
}

int pickCandidateIndex(const std::vector<AmmoCand>& cands, const MagazineSlots& mags,
                       const char* selectedId, int need, bool strict) {
    const int n = static_cast<int>(cands.size());
    if (n == 0) return -1;
    const int cur = selectedIndex(cands, mags, selectedId);
    if (strict) {
        if (cur < 0) return -1;
        const AmmoCand& c = cands[static_cast<size_t>(cur)];
        return mags[static_cast<size_t>(c.magIdx)].mag.canSpendAt(c.slot, need) ? cur : -1;
    }
    const int start = (cur >= 0) ? cur : 0;
    for (int k = 0; k < n; ++k) {
        const int idx = (start + k) % n;
        const AmmoCand& c = cands[static_cast<size_t>(idx)];
        if (mags[static_cast<size_t>(c.magIdx)].mag.canSpendAt(c.slot, need)) return idx;
    }
    return -1;
}

const char* topUsableCandidateId(const MagazineSlots& mags, Mission mission) {
    const std::vector<AmmoCand> cands = collectCandidates(mags, mission);
    for (const AmmoCand& c : cands) {
        const MissileMagazine& mag = mags[static_cast<size_t>(c.magIdx)].mag;
        if (mag.canSpendAt(c.slot, 1)) {
            const MissileAmmoType* a = mag.getSlotAmmo(c.slot);
            return a ? a->id : nullptr;
        }
    }
    return nullptr;
}

}  // namespace

// ════════════════════════════════════════════════════════════
// 发射管自取：尝试从 queue 拉一个请求发射
// ════════════════════════════════════════════════════════════
enum class PullResult { Served, Blocked, Empty, Discarded };
PullResult pullFrom(ShipHardware& hw, std::deque<LaunchCommand>& queue,
                    MissileLauncher& tube, sf::Vector2f hostPos, sf::Vector2f hostVel,
                    std::list<Missile>& missiles) {
    if (queue.empty()) return PullResult::Empty;

    // 队首请求目标存活校验（稳定 ID），死亡 → 弹出丢弃。
    // 无目标也无指向源（驾束 aimSource）→ 无效请求丢弃；
    // 只有 aimSource 的请求（驾束核弹）→ 放行，靠动态指向源制导。
    LaunchCommand& front = queue.front();

    // 该弹所属武器组被【关闭】→ 丢弃订单（不发射；重开也不会补发旧单）。
    // ★ 已入队订单带的是弹种 id，会绕过 pickSlot 的选型 —— 所以这道门必须在这里。
    const WeaponGroup group = (front.mission == Mission::AntiMissile)
                                  ? WeaponGroup::Interceptor : WeaponGroup::AntiShip;
    if (hw.modeOf(group) == EngageMode::Off) { queue.pop_front(); return PullResult::Discarded; }
    Body* liveTarget = nullptr;
    if (front.targetId != 0) {
        for (auto& m : missiles)
            if (m.getId() == front.targetId && !m.isDead()) { liveTarget = &m; break; }
        if (!liveTarget) { queue.pop_front(); return PullResult::Discarded; }
    } else if (front.target) {
        if (front.target->isDead()) { queue.pop_front(); return PullResult::Discarded; }
        liveTarget = front.target;
    } else if (!front.aimSource) {
        queue.pop_front(); return PullResult::Discarded;
    }

    // 定位本次要发射的槽：按弹种 id 精确；未指定 → 按任务挑
    //（候选 = 弹自报能干什么 + 优先级；状态在执行层，cmd 不知道弹架/槽）。
    MissileMagazine* mag = nullptr;
    int slotIdx;
    if (front.missileId)
        slotIdx = hw.findSlotByMissileId(front.missileId, 1, &mag);
    else
        slotIdx = hw.pickSlot(front.mission, 1, &mag);
    if (slotIdx < 0 || !mag) return PullResult::Blocked;   // 无可用备弹 → 保留请求等补弹/装填

    const MissileAmmoType* ammo = mag->getSlotAmmo(slotIdx);
    const int need = ammo ? ammo->ammoPerShot : 1;

    if (!mag->canSpendAt(slotIdx, need)) return PullResult::Blocked;

    LaunchCommand cmd = queue.front();
    queue.pop_front();

    if (tube.isModuleBound()) hostPos = tube.moduleCenter();

    missiles.emplace_back(hostPos, hostVel, tube.ownerType(),
                          liveTarget, *ammo, cmd);
    mag->spendAt(slotIdx, need);

    if (tube.ownerType() == 0) {
        SoundEffectPlayer::getInstance().play("launch", 120.f, 1.f);
    }
    return PullResult::Served;
}

static int RackExpandedCount(const ShipModule& m) {
    return (m.role == ModuleRole::Tank) ? std::clamp(m.tank.rack, 1, kTankRackMax) : 1;
}

// ── 对称镜像：位置/朝向关于 x=0 反射；射界取反并交换 ──
// 与现有手写左右炮数据一致（右 rot=90 arc[-95,90] ↔ 左 rot=-90 arc[-90,95]）。
// 形状本身关于局部 y 轴对称，故 −rotation 即精确镜像；镜像实例各自独立。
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
    // 这样被模块穿透的甲片不显示、不参与碰撞、不计质量；模块自身的甲片随后再建。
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
    out.interceptorQueue.clear(); out.asmQueue.clear();
    out.moduleInstances.clear();
    out.tankSlots.clear();
    out.rcsNozzles.clear(); out.hasRcs = false;
    out.hasEngine = false; out.engineModuleId = -1; out.nozzleModuleId = -1;
    out.nozzlePivotLocal = {0.f, 0.f};
    out.engine = EngineDef{};
    out.combat = cfg.combat;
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
    std::vector<int> sourceIdx, mirrorFlags;
    ExpandModules(cfg.modules, mods, &sourceIdx, &mirrorFlags);

    // 保留展开期的对称信息：源后紧跟镜像 ⇒ 镜像 pairId = 前一个实例。
    out.moduleInstances.resize(mods.size());
    for (int i = 0; i < static_cast<int>(mods.size()); ++i) {
        out.moduleInstances[i].sourceConfigIndex = sourceIdx[i];
        out.moduleInstances[i].mirrored          = (mirrorFlags[i] != 0);
        out.moduleInstances[i].pairId            = out.moduleInstances[i].mirrored
                                                   ? i - 1 : i;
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
        case ModuleRole::Magazine: {
            MagazineSlot slot;
            slot.canBeamRiding = m.magazine.canBeamRiding;
            slot.moduleId     = i;

            // 逐槽装配：从配置槽拷贝弹种 → addSlot
            // ★ 弹头不再在此装配/注入：弹种只存弹头【名字】，导弹发射时自己查硬编码表
            //   （见 Missile 构造），避免"导弹借发射舰硬件生命周期"导致的 use-after-free。
            // ★ 弹种自带全部表现参数（导引率/引信/近炸距离）—— 发射时由弹自读。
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
            assert(!out.hasEngine);   // ★ 引擎 ≤1（当前单推进）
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

    out.m_asmSelectedId         = topUsableCandidateId(out.magazines, Mission::AntiShip);
    out.m_interceptorSelectedId = topUsableCandidateId(out.magazines, Mission::AntiMissile);
}


ShipCapabilities ShipHardware::DeriveInstalled(const ShipConfig& cfg) {
    ShipCapabilities caps;
    for (const auto& m : cfg.modules) {
        switch (m.role) {
        case ModuleRole::Gun:      caps.canFireGun = true; caps.gunSlots++; break;
        case ModuleRole::Launcher: caps.canLaunchMissile = true; caps.missileSlots++; break;
        case ModuleRole::Ciws:     caps.canCIWS = true; break;
        case ModuleRole::Engine:
            caps.canThrust = (m.engine.type != EngineDef::Type::None);
            caps.canAfterburner = (m.engine.type == EngineDef::Type::Fusion);
            caps.engineType = (m.engine.type == EngineDef::Type::Fusion) ? EngineType::Fusion
                            : (m.engine.type == EngineDef::Type::Chemical) ? EngineType::Chemical
                            : EngineType::None;
            break;
        default: break;
        }
    }
    // ── 反舰导弹能力：取所有弹架里声明了 AntiShip 的弹种，Δv / 动力段取最大 ──
    // Δv = Ve·ln(m0/mf)；动力段 = 推进剂 / (推力/Ve)。供发射决策估"追不追得上"。
    for (const auto& m : cfg.modules) {
        if (m.role != ModuleRole::Magazine) continue;
        for (const auto& slot : m.magazine.slots) {
            const MissileAmmoType& a = slot.ammo;
            if (!a.hasRole(Mission::AntiShip)) continue;
            const float dry  = a.dryMass_kg;
            const float prop = a.propellantMass_kg;
            if (dry > 1e-3f && prop > 0.f)
                caps.missileDeltaV_mps = std::max(caps.missileDeltaV_mps,
                    a.exhaustVelocity_mps * std::log((dry + prop) / dry));
            const float mdot = (a.exhaustVelocity_mps > 1e-3f)
                             ? (a.thrust_N / a.exhaustVelocity_mps) : 0.f;
            if (mdot > 1e-3f)
                caps.missileBurnTime_s = std::max(caps.missileBurnTime_s, prop / mdot);
        }
    }

    caps.hasArmor     = !cfg.layers.empty();
    caps.armorLayers  = static_cast<int>(cfg.layers.size());
    caps.maxTurnRate_dps = cfg.maxAngularVel_dps;
    caps.canTrackTarget = cfg.canTrackTarget;
    caps.radarRange_m   = cfg.radarRange_m;
    caps.canRadar       = cfg.canTrackTarget && !cfg.forceNoRadar;
    caps.canECM         = cfg.hasECM && !cfg.forceNoECM;
    caps.canDecoy       = cfg.hasDecoy;
    caps.hasCrew        = cfg.hasCrew;
    caps.canRepair      = cfg.canRepair;
    caps.maxAccel_gees  = 0.f;   // 由引擎运行时计算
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

const MissileMagazine* ShipHardware::findBeamRidingMagazine() const {
    for (const auto& s : magazines)
        if (s.canBeamRiding) return &s.mag;
    return nullptr;
}

// 跨所有弹架按弹种 id 定位"余量≥need"的槽。
// ★ 点名弹种时用它；按任务选弹走 pickSlot。两者都不看弹架（弹架不声明任务）。
int ShipHardware::findSlotByMissileId(const char* missileId, int need, MissileMagazine** outMag) {
    for (auto& ms : magazines) {
        const int idx = ms.mag.slotByMissileId(missileId);
        if (idx >= 0 && ms.mag.canSpendAt(idx, need)) {
            if (outMag) *outMag = &ms.mag;
            return idx;
        }
    }
    return -1;
}


static WeaponGroup groupOfMission(Mission mission) {
    return (mission == Mission::AntiMissile) ? WeaponGroup::Interceptor
                                             : WeaponGroup::AntiShip;
}

int ShipHardware::pickSlot(Mission mission, int need, MissileMagazine** outMag) {
    const WeaponGroup g = groupOfMission(mission);
    const EngageMode  m = modeOf(g);
    if (m == EngageMode::Off) return -1;   // 关闭 → 该组完全不出弹

    const char* selId = (mission == Mission::AntiMissile) ? m_interceptorSelectedId
                                                          : m_asmSelectedId;
    const std::vector<AmmoCand> cands = collectCandidates(magazines, mission);
    const int k = pickCandidateIndex(cands, magazines, selId, need,
                                     /*strict=*/m == EngageMode::Manual);
    if (k < 0) return -1;
    const AmmoCand& c = cands[static_cast<size_t>(k)];
    if (outMag) *outMag = &magazines[static_cast<size_t>(c.magIdx)].mag;
    return c.slot;
}

const MissileAmmoType* ShipHardware::selectedAmmo(Mission mission) const {
    const std::vector<AmmoCand> cands = collectCandidates(magazines, mission);
    if (cands.empty()) return nullptr;
    const char* selId = (mission == Mission::AntiMissile) ? m_interceptorSelectedId
                                                          : m_asmSelectedId;
    const int cur = selectedIndex(cands, magazines, selId);
    const int k = (cur >= 0) ? cur : 0;   // 未点名 → 优先级最高那枚
    const AmmoCand& c = cands[static_cast<size_t>(k)];
    return magazines[static_cast<size_t>(c.magIdx)].mag.getSlotAmmo(c.slot);
}

void ShipHardware::selectAmmo(Mission mission, const char* id) {
    const std::vector<AmmoCand> cands = collectCandidates(magazines, mission);
    const int cur = selectedIndex(cands, magazines, id);
    if (cur < 0) return;   // 不是该任务候选 → 忽略
    const AmmoCand& c = cands[static_cast<size_t>(cur)];
    // 空弹种不可选（否则"显示 == 点击"不成立：pickCandidateIndex 会顺延到别人）
    if (!magazines[static_cast<size_t>(c.magIdx)].mag.canSpendAt(c.slot, 1)) return;
    const MissileAmmoType* a = magazines[static_cast<size_t>(c.magIdx)].mag.getSlotAmmo(c.slot);
    const char* chosen = a ? a->id : nullptr;
    if (mission == Mission::AntiMissile) m_interceptorSelectedId = chosen;
    else                                 m_asmSelectedId         = chosen;
}

void ShipHardware::selectAsmAmmo(const char* id)         { selectAmmo(Mission::AntiShip, id); }
void ShipHardware::selectInterceptorAmmo(const char* id) { selectAmmo(Mission::AntiMissile, id); }

const Gun* ShipHardware::primaryGun() const {
    for (const auto& g : guns)
        if (g.isAlive()) return &g;
    return guns.empty() ? nullptr : &guns[0];
}


void ShipHardware::updateLaunchers(float dt, sf::Vector2f hostPos, sf::Vector2f hostVel,
                                   std::list<Missile>& missiles) {
    for (auto& tube : launchers) {
        tube.advance(dt);
        if (!tube.isAlive()) continue;

        while (tube.getTimer() >= tube.getCooldown()) {
            PullResult r = pullFrom(*this, interceptorQueue, tube, hostPos, hostVel, missiles);
            if (r == PullResult::Empty || r == PullResult::Blocked)
                r = pullFrom(*this, asmQueue, tube, hostPos, hostVel, missiles);

            // 自家两个队列都空、且斜发不可用 → 帮斜发打单
            if (r == PullResult::Empty && interceptorQueue.empty() && asmQueue.empty()
                && railUnavailable()
                && modeOf(WeaponGroup::Interceptor) != EngageMode::Off)
                r = pullFrom(*this, railQueue, tube, hostPos, hostVel, missiles);

            if (r == PullResult::Served) { tube.spendCooldown(); continue; }
            if (r == PullResult::Discarded) continue;   // 弹出无效队首，继续找下一个
            if (r == PullResult::Empty) tube.clampTimerIdle();  // 双队列全空 → 空闲封顶防静默连发
            break;   // Blocked / Empty
        }
    }
}

bool ShipHardware::horizontalUnavailable() {
    bool anyAlive = false;
    for (const auto& l : launchers)
        if (l.isAlive()) { anyAlive = true; break; }
    if (!anyAlive) return true;
    // 管还在但拦截弹打空 → 同样不可用
    return pickSlot(Mission::AntiMissile, 1, nullptr) < 0;
}

bool ShipHardware::railUnavailable() const {
    if (railLaunchers.empty()) return true;
    for (const auto& r : railLaunchers)
        if (r.isAlive() && !r.isReloading() && r.rounds() > 0) return false;
    return true;
}

bool ShipHardware::interceptorSystemAvailable() {
    if (!horizontalUnavailable()) return true;
    for (const auto& r : railLaunchers)
        if (r.isAlive() && (r.rounds() > 0 || r.reloadsLeft() > 0)) return true;
    return false;
}

void ShipHardware::updateRailLaunchers(float dt, sf::Vector2f hostPos, sf::Vector2f hostVel,
                                       float shipWorldAngleRad, float tolRad,
                                       std::list<Missile>& missiles) {
    const bool modeOff = (modeOf(WeaponGroup::Interceptor) == EngageMode::Off);
    if (modeOff) {
        // 关闭：已拉走的单退回来源队列，等重新开启后继续
        for (auto& rl : railLaunchers) {
            if (rl.hasOrder()) {
                if (rl.orderFromOwnQueue()) railQueue.push_front(rl.order());
                else                        interceptorQueue.push_front(rl.order());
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

    const bool horizDown = horizontalUnavailable();

    for (auto& rl : railLaunchers) {
        if (!rl.hasOrder() && !modeOff) {
            // 自家队列：只挑目标在射界内的单
            for (auto it = railQueue.begin(); it != railQueue.end(); ++it) {
                if (rl.canTake(*it, shipWorldAngleRad, missiles)) {
                    rl.takeOrder(*it, true);
                    railQueue.erase(it);
                    break;
                }
            }
            // 自家没有可接的单、且水平不可用 → 帮水平队列
            if (!rl.hasOrder() && horizDown) {
                for (auto it = interceptorQueue.begin(); it != interceptorQueue.end(); ++it) {
                    if (rl.canTake(*it, shipWorldAngleRad, missiles)) {
                        rl.takeOrder(*it, false);
                        interceptorQueue.erase(it);
                        break;
                    }
                }
            }
        }

        const RailLauncher::Result res =
            rl.update(dt, hostPos, hostVel, shipWorldAngleRad, tolRad, missiles);

        if (res == RailLauncher::Result::Returned) {
            if (rl.orderFromOwnQueue()) railQueue.push_front(rl.order());
            else                        interceptorQueue.push_front(rl.order());
        }
    }
}
