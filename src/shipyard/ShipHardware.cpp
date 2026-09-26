#include "ShipHardware.h"
#include "core/Constants.h"   // Const::PI
#include "../world/music.h"
#include "../entities/Missile.h"
#include "../system/fluid/Tank.h"   // TankCapacityKg (储罐容量按几何推导)
#include <cassert>
#include <cstring>
#include <algorithm>   // std::min (Nozzle 尾缘半宽推导)
#include <cmath>       // std::cos/sin (Nozzle 尾缘锚点旋转)

// ════════════════════════════════════════════════════════════
// 发射管自取：尝试从 queue 拉一个请求发射
// ════════════════════════════════════════════════════════════
enum class PullResult { Served, Blocked, Empty, Discarded };
//   Served    已发射（扣弹药，扣冷却）
//   Blocked   队首请求有效但弹架不可用（弹药不足/弹架被毁/无对应备弹）→ 保留请求，本管本帧停止
//   Empty     队列空
//   Discarded 队首请求目标已死 → 弹出丢弃，继续找下一个
PullResult pullFrom(ShipHardware& hw, std::deque<LaunchCommand>& queue,
                    MissileLauncher& tube, sf::Vector2f hostPos, sf::Vector2f hostVel,
                    std::list<Missile>& missiles) {
    if (queue.empty()) return PullResult::Empty;

    // 队首请求目标存活校验（稳定 ID），死亡 → 弹出丢弃。
    // 无目标也无指向源（驾束 aimSource）→ 无效请求丢弃；
    // 只有 aimSource 的请求（驾束核弹）→ 放行，靠动态指向源制导。
    LaunchCommand& front = queue.front();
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

    // 弹药不足/弹架被毁 → 保留请求等补弹
    if (!mag->canSpendAt(slotIdx, need)) return PullResult::Blocked;

    LaunchCommand cmd = queue.front();
    queue.pop_front();

    // 绑定模块后从发射管挂架位置发射
    if (tube.isModuleBound()) hostPos = tube.moduleCenter();

    missiles.emplace_back(hostPos, hostVel, tube.ownerType(),
                          liveTarget, *ammo, cmd);
    mag->spendAt(slotIdx, need);

    if (tube.ownerType() == 0) {
        SoundEffectPlayer::getInstance().play("launch", 120.f, 1.f);
    }
    return PullResult::Served;
}

// ── 储罐组展开：rack=N 的罐模块 → N 个沿模块本地 +x 并排的【独立】模块 ──
// 单个模块展开几个（非储罐角色恒 1）—— 展开条数与下标映射的唯一判定式
static int RackExpandedCount(const ShipModule& m) {
    return (m.role == ModuleRole::Tank) ? std::clamp(m.tank.rack, 1, kTankRackMax) : 1;
}

// ★ 装甲几何与硬件装配必须用同一份展开表：两侧的下标都是装甲模块 id。
//   整排中心 = mount 的 (cx,cy)；第 i 个罐中心偏移 (i−(N−1)/2)·罐心间距（跟着 rotation 转），
//   罐心间距 = 单罐宽 + kTankRackGap_m（相邻两罐留 5 cm 间隙）。
//   无罐组时就是 cfg.modules 的拷贝 —— 下游不需要分支。
static void ExpandRackModules(const std::vector<ShipModule>& in,
                              std::vector<ShipModule>& out) {
    out.clear();
    for (const auto& m : in) {
        const int n = RackExpandedCount(m);
        if (n <= 1) { out.push_back(m); continue; }

        const float fac   = RackVoidFactor(n);
        const float pitch = m.geom.hw * 2.f + kTankRackGap_m;   // 罐心间距
        const float rot = m.geom.rotation_deg * Const::PI / 180.f;
        const float cr  = std::cos(rot), sr = std::sin(rot);
        for (int i = 0; i < n; ++i) {
            ShipModule t = m;
            const float d = (static_cast<float>(i) - (n - 1) * 0.5f) * pitch;
            t.geom.cx = m.geom.cx + d * cr;
            t.geom.cy = m.geom.cy + d * sr;
            t.tank.voidFactor = fac;      // 虚空容积系数：排内每个罐各一份
            out.push_back(std::move(t));
        }
    }
}

void ShipHardware::ExpandedModuleRange(const ShipConfig& cfg, int mi, int& start, int& count) {
    start = 0;
    count = 1;
    if (mi < 0 || mi >= static_cast<int>(cfg.modules.size())) return;
    for (int i = 0; i < mi; ++i) start += RackExpandedCount(cfg.modules[i]);
    count = RackExpandedCount(cfg.modules[mi]);
}

// ============================================================
// BuildArmorGeometry — 装甲几何装配（Build 前半段，编辑器预览共用）
// ============================================================

void ShipHardware::BuildArmorGeometry(ArmorSystem& armor, const ShipConfig& cfg) {
    armor.SetBlockWidth(kBlockW_m);
    armor.SetSegmentLen(kSegLen_m);
    // ★ 装配不变量: 装甲层 id = cfg.layers 下标 (按序 AddLayer, 无过滤/重排)。
    //   编辑器选中层高亮(m_selLayers 存 cfg 下标)与运行时装甲板 layerId 依赖此一一对应。
    for (size_t li = 0; li < cfg.layers.size(); ++li) {
        const auto& layer = cfg.layers[li];
        armor.AddLayer(layer.material, layer.thickness_m);
        if (!layer.hullSections.empty())
            armor.BuildHull(static_cast<int>(li), layer.hullSections);
    }
    // 整船反射开关（船级，非逐层）：对所有装甲统一热辐射 99% 减免
    armor.SetReflective(cfg.isReflective);
    // 模块几何：顺序 = 展开后顺序 → 装甲模块索引与装配 moduleId 对齐
    std::vector<ShipModule> mods;
    ExpandRackModules(cfg.modules, mods);
    std::vector<ModuleSpec> specs;
    specs.reserve(mods.size());
    for (const auto& m : mods) specs.push_back(m.geom);
    if (!specs.empty()) armor.BuildModules(specs);
}

// ============================================================
// Build — 配置 → 运行时硬件（装甲 + 子系统模块）
// ============================================================

// 模块半宽：Trap 的 hw 在 −y 端、bottomHW 在 +y 端（见 ArmorSystem::BuildModules 的顶点式）。
//   Rect / Oct 两端相同。喷焰取【喷流方向那一端】的半宽。
float ShipHardware::ModuleHalfWidthAt(const ModuleSpec& g, bool atNegY) {
    switch (g.shape) {
        case ModuleShape::Rect: return g.hw;
        case ModuleShape::Trap: return atNegY ? g.hw
                                              : ((g.bottomHW > 0.f) ? g.bottomHW : g.hw);
        case ModuleShape::Oct:  return std::min(g.hw, g.hh) * 0.41421356f;
    }
    return 0.f;
}

void ShipHardware::Build(ShipHardware& out, ArmorSystem& armor,
                         const ShipConfig& cfg, int ownerType) {
    // ── 重置输出（就地清空，不做任何移动）──
    out.guns.clear(); out.ciws.clear();
    out.launchers.clear(); out.magazines.clear();
    out.interceptorQueue.clear(); out.asmQueue.clear();
    out.tankSlots.clear();
    out.rcsNozzles.clear(); out.hasRcs = false;
    out.hasEngine = false; out.engineModuleId = -1; out.nozzleModuleId = -1;
    out.nozzlePivotLocal = {0.f, 0.f};
    out.engine = EngineDef{};
    out.combat = cfg.combat;
    out.installedCaps = DeriveInstalled(cfg);

    // ── 装甲几何（分辨率 = 全船统一的生成时常数；不进配置文件）──
    BuildArmorGeometry(armor, cfg);

    // ── 船-船碰撞韧性: 玩家薄壳(1次撞塌) / 敌舰厚壳(10次) ──
    {
        const int health = (ownerType == 0) ? 1 : 10;
        for (auto& p : armor.GetPlates()) p.collisionHealth = health;
    }

    // ── 子系统装配 ──
    // ★ 遍历展开表（储罐组 → N 个独立罐）：下标 i = 装甲模块 id，
    //   必须与 BuildArmorGeometry 同序 —— 两处都走 ExpandRackModules。
    std::vector<ShipModule> mods;
    ExpandRackModules(cfg.modules, mods);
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
            // 通用发射管：无任务/无弹架绑定，从共享队列自取
            out.launchers.emplace_back(m.launcher.cooldown_s, ownerType);
            out.launchers.back().bindModule(&armor, i);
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
            TankSlot slot{ m.tank, i, sf::Vector2f{ m.geom.cx, m.geom.cy } };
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
            // 尾缘 = 模块局部 +y 边 (舰尾向); 中心绕模块中心旋转, 轴向 Rot(rotRad)·(0,1)
            out.nozzleTailLocal = { g.cx - g.hh * sinR, g.cy + g.hh * cosR };
            out.nozzleTailAxis  = { -sinR, cosR };
            // 矢量摆动枢轴 = 顶边中点（模块局部 -y 边，船头向）= 中心 + Rot(rotRad)·(0,−hh)
            out.nozzlePivotLocal = { g.cx + g.hh * sinR, g.cy - g.hh * cosR };
            // 尾缘半宽 = +y 端半宽（主发喷流朝 +y）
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
            for (int k = 0; k < n; ++k) {
                const float a = (m.geom.rotation_deg + angles[k]) * Const::PI / 180.f;
                // 边中点（相对模块中心，未旋转）：0 → −y 边；−90 → −x 边；+90 → +x 边
                const sf::Vector2f e = (angles[k] < 0.f) ? sf::Vector2f{ -sideHW, 0.f }
                                     : (angles[k] > 0.f) ? sf::Vector2f{  sideHW, 0.f }
                                                         : sf::Vector2f{ 0.f, -m.geom.hh };
                const sf::Vector2f p{ m.geom.cx + e.x * cr - e.y * sr,
                                      m.geom.cy + e.x * sr + e.y * cr };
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
}

// ============================================================
// DeriveInstalled — 从模块清单推导"已安装"能力（静态）
// ============================================================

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

// ============================================================
// FindEngine — 查找引擎模块
// ============================================================

const EngineDef* ShipHardware::FindEngine(const ShipConfig& cfg) {
    for (const auto& m : cfg.modules)
        if (m.role == ModuleRole::Engine) return &m.engine;
    return nullptr;
}

// ============================================================
// 查询
// ============================================================

// 炮管视觉组装：Gun/Ciws 运行时状态 → BarrelRenderInfo（世界坐标，根部枢转）。
// 层序由 ShipRenderer::draw 决定（炮管画在体积之上、模块填充之下），此处只管数据。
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

// ════════════════════════════════════
// 选弹 — 任务 → 弹槽
// ════════════════════════════════════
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

// 手动锚点在候选序里的下标；无锚点 / 锚点已不在（弹尽或已卸下）→ -1（退回首位）。
int anchorIndex(const std::vector<AmmoCand>& cands, const MagazineSlots& mags,
                const char* anchorId) {
    if (!anchorId) return -1;
    for (int k = 0; k < static_cast<int>(cands.size()); ++k) {
        const AmmoCand& c = cands[k];
        const MissileAmmoType* a = mags[static_cast<size_t>(c.magIdx)].mag.getSlotAmmo(c.slot);
        if (a && a->id && std::strcmp(a->id, anchorId) == 0) return k;
    }
    return -1;
}

// 在候选序上取"第一个够打的槽"的候选下标；全不够打 → -1。
int pickCandidateIndex(const std::vector<AmmoCand>& cands, const MagazineSlots& mags,
                       const char* anchorId, int need) {
    const int n = static_cast<int>(cands.size());
    if (n == 0) return -1;
    const int cur = anchorIndex(cands, mags, anchorId);
    for (int k = 0; k < n; ++k) {
        const int idx = (cur + 1 + k) % n;
        const AmmoCand& c = cands[static_cast<size_t>(idx)];
        if (mags[static_cast<size_t>(c.magIdx)].mag.canSpendAt(c.slot, need)) return idx;
    }
    return -1;
}

}  // namespace

int ShipHardware::pickSlot(Mission mission, int need, MissileMagazine** outMag) {
    const std::vector<AmmoCand> cands = collectCandidates(magazines, mission);
    const int k = pickCandidateIndex(cands, magazines, m_asmAnchorId, need);
    if (k < 0) return -1;
    const AmmoCand& c = cands[static_cast<size_t>(k)];
    if (outMag) *outMag = &magazines[static_cast<size_t>(c.magIdx)].mag;
    return c.slot;
}

const MissileAmmoType* ShipHardware::selectedAsmAmmo() const {
    const std::vector<AmmoCand> cands = collectCandidates(magazines, Mission::AntiShip);
    const int k = pickCandidateIndex(cands, magazines, m_asmAnchorId, 1);
    if (k < 0) return nullptr;
    const AmmoCand& c = cands[static_cast<size_t>(k)];
    return magazines[static_cast<size_t>(c.magIdx)].mag.getSlotAmmo(c.slot);
}

void ShipHardware::cycleAsmAmmo() {
    const std::vector<AmmoCand> cands = collectCandidates(magazines, Mission::AntiShip);
    const int n = static_cast<int>(cands.size());
    if (n == 0) { m_asmAnchorId = nullptr; return; }

    // 前进到下一个"有弹可发"的弹种；一轮找不到 → 停在原处（与 Gun::selectNextSlot 同口径）。
    const int cur = anchorIndex(cands, magazines, m_asmAnchorId);
    for (int k = 1; k <= n; ++k) {
        const AmmoCand& c = cands[static_cast<size_t>((cur + k + n) % n)];
        if (!magazines[static_cast<size_t>(c.magIdx)].mag.canSpendAt(c.slot, 1)) continue;
        const MissileAmmoType* a = magazines[static_cast<size_t>(c.magIdx)].mag.getSlotAmmo(c.slot);
        m_asmAnchorId = a ? a->id : nullptr;
        return;
    }
}

// 直接选中指定弹种 id（右下武器框点击某一行用）。
// ★ 关键：m_asmAnchorId 的语义是【轮转起点】，不是"当前选中项" —— pickCandidateIndex
//   从 anchor 的【下一个】开始取（见该函数）。故要让第 hit 项成为实际选中项，
//   锚点必须记它的【前一项】，否则会出现"点了 A 却选中 B"的错位。
// ★ 复用同一套候选序（collectCandidates）与同一套出口（m_asmAnchorId），
//   不引入第二套选弹逻辑；未命中候选序（例如纯拦截弹）→ 无操作。
void ShipHardware::selectAsmAmmoById(const char* missileId) {
    if (!missileId || !*missileId) return;

    const std::vector<AmmoCand> cands = collectCandidates(magazines, Mission::AntiShip);
    const int n = static_cast<int>(cands.size());
    if (n == 0) return;

    int hit = -1;
    for (int k = 0; k < n; ++k) {
        const AmmoCand& c = cands[static_cast<size_t>(k)];
        const MissileAmmoType* a = magazines[static_cast<size_t>(c.magIdx)].mag.getSlotAmmo(c.slot);
        if (a && a->id && std::strcmp(a->id, missileId) == 0) { hit = k; break; }
    }
    if (hit < 0) return;   // 不在反舰候选序里 → 无操作

    const AmmoCand& prev = cands[static_cast<size_t>((hit - 1 + n) % n)];
    const MissileAmmoType* a = magazines[static_cast<size_t>(prev.magIdx)].mag.getSlotAmmo(prev.slot);
    m_asmAnchorId = a ? a->id : nullptr;
}

const Gun* ShipHardware::primaryGun() const {
    for (const auto& g : guns)
        if (g.isAlive()) return &g;
    return guns.empty() ? nullptr : &guns[0];
}

// ============================================================
// updateLaunchers — 每帧驱动所有发射管自取共享队列发射
// ============================================================
// 每根存活管：冷却到 → 先拉高优先拦截队列，空了/被堵再拉对舰队列。
// 任意管可发射任意任务 → 多管互为备份（死一根 = 少一个消费者）。
// 队列只分优先级（拦截高 / 对舰低）；弹架定位由订单的 弹种 id / 任务 决定。
// ============================================================

void ShipHardware::updateLaunchers(float dt, sf::Vector2f hostPos, sf::Vector2f hostVel,
                                   std::list<Missile>& missiles) {
    for (auto& tube : launchers) {
        tube.advance(dt);
        if (!tube.isAlive()) continue;

        while (tube.getTimer() >= tube.getCooldown()) {
            PullResult r = pullFrom(*this, interceptorQueue, tube, hostPos, hostVel, missiles);
            // 拦截队列空/队首被堵 → 转而对舰队列（不因拦截被堵而停摆对舰）
            if (r == PullResult::Empty || r == PullResult::Blocked)
                r = pullFrom(*this, asmQueue, tube, hostPos, hostVel, missiles);

            if (r == PullResult::Served) { tube.spendCooldown(); continue; }
            if (r == PullResult::Discarded) continue;   // 弹出无效队首，继续找下一个
            if (r == PullResult::Empty) tube.clampTimerIdle();  // 双队列全空 → 空闲封顶防静默连发
            break;   // Blocked / Empty
        }
    }
}
