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

    // 定位本次要发射的槽：按弹种 id 精确；未指定 → 按角色（isInterceptor）跨弹架选。
    // ★ 不再按弹架 mission 路由 —— 通用载荷（一弹架混装反舰/拦截）也可发任意备弹。
    MissileMagazine* mag = nullptr;
    int slotIdx;
    if (front.missileId)
        slotIdx = hw.findSlotByMissileId(front.missileId, 1, &mag);
    else
        slotIdx = hw.findSlotByRole(!front.isInterceptor, 1, &mag);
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

// ============================================================
// BuildArmorGeometry — 装甲几何装配（Build 前半段，编辑器预览共用）
// ============================================================

void ShipHardware::BuildArmorGeometry(ArmorSystem& armor, const ShipConfig& cfg) {
    armor.SetBlockWidth(cfg.blockWidth_m);
    armor.SetSegmentLen(cfg.armorSegmentLen_m);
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
    // 模块几何：顺序 = cfg.modules 顺序 → 装甲模块索引与配置下标对齐
    std::vector<ModuleSpec> specs;
    specs.reserve(cfg.modules.size());
    for (const auto& m : cfg.modules) specs.push_back(m.geom);
    if (!specs.empty()) armor.BuildModules(specs);
}

// ============================================================
// Build — 配置 → 运行时硬件（装甲 + 子系统模块）
// ============================================================

void ShipHardware::Build(ShipHardware& out, ArmorSystem& armor,
                         const ShipConfig& cfg, int ownerType) {
    // ── 重置输出（就地清空，不做任何移动）──
    out.guns.clear(); out.ciws.clear();
    out.launchers.clear(); out.magazines.clear();
    out.interceptorQueue.clear(); out.asmQueue.clear();
    out.tankSlots.clear();
    out.hasEngine = false; out.engineModuleId = -1; out.nozzleModuleId = -1;
    out.engine = EngineDef{};
    out.combat = cfg.combat;
    out.installedCaps = DeriveInstalled(cfg);

    // ── 装甲几何 ──
    BuildArmorGeometry(armor, cfg);

    // ── 船-船碰撞韧性: 玩家薄壳(1次撞塌) / 敌舰厚壳(10次) ──
    {
        const int health = (ownerType == 0) ? 1 : 10;
        for (auto& p : armor.GetPlates()) p.collisionHealth = health;
    }

    // ── 子系统装配 ──
    for (int i = 0; i < static_cast<int>(cfg.modules.size()); ++i) {
        const auto& m = cfg.modules[i];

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
            slot.mission      = m.magazine.mission;
            slot.canBeamRiding = m.magazine.canBeamRiding;
            slot.moduleId     = i;

            // 逐槽装配：从配置槽拷贝弹种 → addSlot
            // ★ 战斗部实例不再在此装配/注入——导弹发射时凭槽内 warheadDef 自造自持
            //   （见 Missile 构造），避免"导弹借发射舰硬件生命周期"导致的 use-after-free。
            // ★ 调参（导引率/引信/近炸距离）不随槽 —— 发射时由 cmd 层下发（见 ShipCommand）。
            for (const auto& cs : m.magazine.slots) {
                MissileAmmoType resolved = cs.ammo;      // 弹种拷贝（含 id/warheadDef，id 驻留注册表池）
                slot.mag.addSlot(resolved, cs.count);
            }
            slot.mag.bindModule(&armor, i);
            out.magazines.push_back(std::move(slot));
            break;
        }
        case ModuleRole::Tank: {
            TankSlot slot{ m.tank, i };
            slot.def.capacity_kg = TankCapacityKg(m.geom.hw, m.geom.hh, slot.def.fluid);  // ★ 硬件推导: 胶囊体积×密度
            out.tankSlots.push_back(slot);
            break;
        }
        case ModuleRole::Engine:
            assert(!out.hasEngine);   // ★ 引擎 ≤1（当前单推进）
            out.hasEngine      = true;
            out.engineModuleId = i;
            out.engine         = m.engine;
            out.engine.reactorVolume_m3 = ReactorVolumeM3(m.geom.hw);  // ★ 硬件推导: 半球宽为半径的球体积
            break;
        case ModuleRole::Nozzle: {
            out.nozzleModuleId = i;
            const ModuleSpec& g = m.geom;
            float rotRad = g.rotation_deg * Const::PI / 180.f;
            float cosR = std::cos(rotRad), sinR = std::sin(rotRad);
            // 尾缘 = 模块局部 +y 边 (舰尾向); 中心绕模块中心旋转, 轴向 Rot(rotRad)·(0,1)
            out.nozzleTailLocal = { g.cx - g.hh * sinR, g.cy + g.hh * cosR };
            out.nozzleTailAxis  = { -sinR, cosR };
            // 尾缘半宽: Trap→底部 bottomHW, Rect→hw, Oct→平头端面 r·E
            float w = 0.f;
            switch (g.shape) {
                case ModuleShape::Rect: w = g.hw; break;
                case ModuleShape::Trap: w = (g.bottomHW > 0.f) ? g.bottomHW : g.hw; break;
                case ModuleShape::Oct:  w = std::min(g.hw, g.hh) * 0.41421356f; break;  // 平头端面
            }
            out.nozzleTailHalfWidth = w;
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
// ★ 路由依据是弹种 id，与弹架 mission 无关 → 通用载荷（一弹架混装反舰/拦截）天然成立。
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

// 跨所有弹架按角色挑槽：反舰(true)优先核战斗部、拦截(false)优先动能战斗部。
// 无角色匹配 → -1（下单方据此丢弃/跳过，不拿错误弹种硬发）。
int ShipHardware::findSlotByRole(bool antiShip, int need, MissileMagazine** outMag) {
    for (auto& ms : magazines) {
        MissileMagazine& mag = ms.mag;
        for (int i = 0; i < mag.getSlotCount(); ++i) {
            if (!mag.canSpendAt(i, need)) continue;
            const MissileAmmoType* a = mag.getSlotAmmo(i);
            if (!a) continue;
            const bool isNuclear = (a->warheadDef.kind == WarheadDef::Kind::Nuclear);
            if (isNuclear == antiShip) {
                if (outMag) *outMag = &mag;
                return i;
            }
        }
    }
    return -1;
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
// 队列只分优先级（拦截高 / 对舰低）；弹架定位由订单的弹种 id / 角色决定，不再按 mission。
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
