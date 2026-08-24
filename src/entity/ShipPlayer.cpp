#include "ShipPlayer.h"
#include "Bullet.h"
#include "Missile.h"
#include "ShipEnemy.h"
#include "../world/Nagv.h"
#include "../world/music.h"
#include "../world/effects.h"
#include "../world/AreaDamage.h"
#include "../world/FireControl.h"
#include "../world/ShipRenderer.h"
#include <cmath>
#include <algorithm>

// ============================================================
// 构造
// ============================================================

ShipPlayer::ShipPlayer(const ShipConfig& cfg, sf::Vector2f pos, sf::Vector2f vel)
    : Body(pos, vel, 1.f, 0.f, 0.f)   // dryMass 由下方质量模型覆盖
    , m_fireControl(0, cfg.combat)   // ownerType = 0 (player side)
{
    // ── 装配硬件：装甲几何 + 子系统模块 + 能力 + 交战规则 ──
    ShipHardware::Build(m_hardware, armor, cfg, 0);

    // ── 流体系统：从 Tank 模块装配 ──
    for (const auto& ts : m_hardware.tankSlots) {
        int id = m_fluid.addTank(ts.def.fluid, ts.def.capacity_kg,
                                 ts.def.priority, ts.def.reserveFraction);
        m_fluid.bindTankModule(id, &armor, ts.moduleId);
    }

    // ── 引擎 ──
    if (m_hardware.hasEngine &&
        m_hardware.engine.type == EngineDef::Type::Fusion) {
        // 储罐容量作为反应堆初始燃料量
        float deutCap = 0.f, h2oCap = 0.f;
        for (const auto& ts : m_hardware.tankSlots) {
            if (ts.def.fluid == FluidType::Deut)      deutCap = ts.def.capacity_kg;
            else if (ts.def.fluid == FluidType::H2O)  h2oCap = ts.def.capacity_kg;
        }
        m_propulsion.init(m_hardware.engine.reactorVolume_m3,
                          m_hardware.engine.expansionRatio,
                          deutCap, h2oCap);
        // ★ 引擎绑定自身模块（被摧毁 → 引擎失能）
        m_propulsion.bindModule(&armor, m_hardware.engineModuleId);
    }
    fuelMass = m_fluid.getTotal(FluidType::Deut) + m_fluid.getTotal(FluidType::H2O);

    // ── 角运动：刚体力学（质心 + 转动惯量来自质量模型，"干质量"退役）──
    setAngularMode(AngularMode::Simulated);
    m_maxAngVel   = cfg.maxAngularVel_dps;
    m_maxAngAccel = cfg.angularAccel_dps2;
    m_mass.build(cfg);
    dryMass = m_mass.structuralMass;           // 平移质量 = 模型结构质量
    float m; sf::Vector2f com; float fullI;
    m_mass.evaluate(1.f, m, com, fullI);       // 满载质心/惯量（初始满燃料）
    setComLocal(com);
    setMomentOfInertia(fullI);
    // 动量轮扭矩：0 → 满载时恰好满足 maxAngAccel（I 大 → 实际 α 小 → 真变慢）
    m_wheelTorque = (cfg.reactionWheelTorque_Nm > 0.f)
        ? cfg.reactionWheelTorque_Nm
        : cfg.angularAccel_dps2 * (3.14159265f / 180.f) * fullI;

    // ── 乘员（cfg.crewHP 现在真正被使用）──
    m_maxCrewHP = cfg.crewHP;
    m_crewHP    = cfg.crewHP;
}

// ============================================================
// 核弹引爆请求（空格 → PlayingState 执行引爆）
// ============================================================

bool ShipPlayer::consumeDetonateNuke() {
    if (m_detonateNukeRequest) {
        m_detonateNukeRequest = false;
        return true;
    }
    return false;
}

// ============================================================
// executeCommand — 设状态（积分前）
// ============================================================
// 只设置推进/旋转/反应堆意图 + 核弹请求；不开火。
// 开火（主炮/CIWS/拦截/导弹）在 updatePhysics 之后由 fireWeapons 执行，
// 用积分后的炮口位置，避免子弹出生点落后渲染的船体。

std::vector<TelemetrySnapshot::Feedback>
ShipPlayer::executeCommand(const ShipCommand& cmd, float dt) {
    std::vector<TelemetrySnapshot::Feedback> results;

    // ── 推进 ──
    m_thrustActive   = (cmd.thrustRequest > 0.f);  // W 键
    m_cmdThrottle    = cmd.throttleTarget;          // Z/X 键目标
    m_cmdAfterburner = cmd.afterburnerTarget;       // LShift/LCtrl 键目标 (k)
    m_shiftHeld      = cmd.shiftHeld;               // Shift 物理按下

    auto fb = executeThrust(cmd, dt);
    if (!fb.result.empty() && fb.result != "OK") results.push_back(fb);

    // ── 旋转 ──
    executeRotation(cmd, dt);

    // ── 核弹引爆（空格）──
    if (cmd.detonateNuke.active) {
        m_detonateNukeRequest = true;   // 由 PlayingState 消费并执行引爆
    }

    // ── 反应堆 ──
    if (cmd.reactor.active) {
        auto fb4 = executeReactor(cmd.reactor);
        if (!fb4.result.empty()) results.push_back(fb4);
    }

    return results;
}

// ============================================================
// fireWeapons — 开火（物理积分后）
// ============================================================
// 用积分后的 position/angle 计算炮口，保证子弹出生点与渲染的船体对齐。
// 含：炮管预转、主炮、火控触发/评估、CIWS、导弹发射、发射管自取。

std::vector<TelemetrySnapshot::Feedback>
ShipPlayer::fireWeapons(const ShipCommand& cmd, float dt,
                        std::vector<Bullet>& bullets,
                        std::list<Missile>& missiles,
                        int& bulletId) {
    std::vector<TelemetrySnapshot::Feedback> results;

    // ── ★ 炮管常开预转 (跟随鼠标, 与开火解耦) ──
    updateGunBarrels(dt, cmd.aimPoint);

    // ── 主炮（所有存活炮齐射）──
    if (cmd.fireGun.active) {
        auto fb2 = executeGun(cmd.fireGun, dt, bullets, bulletId);
        if (!fb2.result.empty()) results.push_back(fb2);
    }

    // ── 火控触发（读取 ShipCommand 的玩家意图 → FireControl）──
    if (cmd.launchASM.active) {
        m_fireControl.triggerASM();
    }
    if (cmd.launchNuke.active) {
        m_fireControl.triggerNuke();
    }

    // ── ★ 火控评估：每帧调用一次，拦截批次直接入 hw.interceptorQueue ──
    auto fcOrders = m_fireControl.evaluate(dt, missiles, position, velocity,
                                           m_hardware);

    // ── CIWS（目标由 FireControl 分配, 所有存活炮台共享同一目标）──
    {
        bool anyEngaged = false;
        float shipAng = angle * 3.14159265f / 180.f;   // 船头世界角 → CIWS 炮塔跟踪
        for (auto& ciws : m_hardware.ciws) {
            if (!ciws.isAlive()) continue;   // 炮台模块被摧毁 → 跳过
            ciws.update(dt, hullOrigin(), velocity, shipAng, fcOrders.ciwsTarget, bullets, bulletId);
            anyEngaged = true;
        }
        if (anyEngaged && fcOrders.ciwsTarget) {
            results.push_back({"CIWS", "ENGAGED"});
        }
    }

    // ── 导弹发射（ASM 齐射 / 驾束核弹 → 共享队列；发射管自取，互为备份）──
    {
        int totalQueued = 0;

        // 对舰齐射 — 全部入 asmQueue（管按冷却节奏自取，双管并行）
        if (fcOrders.launchASM && fcOrders.asmTarget && fcOrders.asmCount > 0) {
            MissileMagazine* mag = nullptr;
            const int slotIdx = m_hardware.findSlotByRole(true, 1, &mag);   // 反舰 → 优先核战斗部槽
            const MissileAmmoType* ammo = mag ? mag->getSlotAmmo(slotIdx) : nullptr;
            if (ammo) {
                const float navGain = mag->getSlotNavGain(slotIdx);   // ★ 导引率随槽（下单时快照）
                const FuzeMode fuze = mag->getSlotFuze(slotIdx);      // ★ 引信模式随槽
                for (int i = 0; i < fcOrders.asmCount; ++i) {
                    LaunchCommand lc;
                    lc.target          = fcOrders.asmTarget;
                    lc.missileId       = ammo->id;
                    lc.navGain         = navGain;
                    lc.fuze            = fuze;
                    lc.proxDist        = mag->getSlotProxDist(slotIdx);
                    lc.contactStandoff = mag->getSlotContactStandoff(slotIdx);
                    m_hardware.asmQueue.push_back(lc);
                }
                m_fireControl.reportASMLaunched(fcOrders.asmCount);
                totalQueued += fcOrders.asmCount;
            } else {
                // 本舰无反舰备弹 → 丢弃批次（防 pending 泄漏）
                m_fireControl.reportASMLaunched(fcOrders.asmCount);
            }
        }

        // 驾束核弹 — 入 asmQueue（beam-riding 弹架）
        if (fcOrders.launchNuke) {
            if (const MissileMagazine* mag = m_hardware.findBeamRidingMagazine()) {
                const MissileAmmoType* ammo = mag->getSlotAmmo(0);   // 驾束弹架第一个槽的弹种
                LaunchCommand lc;
                lc.aimSource       = m_fireControl.nukeAimSource();  // ★ 驾束制导
                lc.missileId       = ammo ? ammo->id : nullptr;
                lc.navGain         = m_hardware.combat.nuke.navGain;
                lc.fuze            = FuzeMode::Proximity;
                lc.proxDist        = m_hardware.combat.nuke.proxDist;
                lc.contactStandoff = m_hardware.combat.nuke.contactStandoff;
                m_hardware.asmQueue.push_back(lc);
                totalQueued++;
            }
        }

        if (totalQueued > 0) {
            results.push_back({"MISSILE", "LAUNCHED"});
        }
    }

    // ── 发射管自取双队列（拦截优先；本帧评估入队的批次立即可发）──
    m_hardware.updateLaunchers(dt, hullOrigin(), velocity, missiles);

    return results;
}

// ============================================================
// 推进执行
// ============================================================

TelemetrySnapshot::Feedback ShipPlayer::executeThrust(const ShipCommand& cmd, float dt) {
    (void)cmd; (void)dt;
    TelemetrySnapshot::Feedback fb{"THRUST", "OK"};

    // 直接使用命令值，不额外 ramp（Z/X/Shift/Ctrl 已提供 1.0/s 速率）
    m_propulsion.setThrottle(m_cmdThrottle);
    m_propulsion.setAfterburner(m_cmdAfterburner);

    return fb;
}

// ============================================================
// 旋转执行
// ============================================================

TelemetrySnapshot::Feedback ShipPlayer::executeRotation(const ShipCommand& cmd, float dt) {
    // turnRequest ∈ [-1, 1] → 目标角速度
    float targetAngVel = cmd.turnRequest * m_maxAngVel;
    float error = targetAngVel - angularVelocity;

    // 直接计算所需角加速度，clamp 到物理上限
    // ★ 防极端帧时间除零（dt=0 → 0/0=NaN 污染运动状态）
    float alpha = (dt > 1e-6f) ? error / dt : error * 1e6f;
    if (alpha >  m_maxAngAccel) alpha =  m_maxAngAccel;
    if (alpha < -m_maxAngAccel) alpha = -m_maxAngAccel;

    float I = getMomentOfInertia();
    // 魔法动量轮：请求扭矩 = α·I，轮子固定扭矩上限截断。
    // 满载时 α == alpha（手感不变）；I 增大 → 实际角加速度 α = τ_wheel/I 变小 → 真变慢。
    float torque = alpha * I;
    if (torque >  m_wheelTorque) torque =  m_wheelTorque;
    if (torque < -m_wheelTorque) torque = -m_wheelTorque;
    applyTorque(torque);
    return {"ROTATION", "OK"};
}

// ============================================================
// 主炮执行（所有存活炮齐射）
// ============================================================

// 每帧常跑: 炮管预转。aimPoint 来自常开通道(鼠标), 不依赖开火命令。
void ShipPlayer::updateGunBarrels(float dt, sf::Vector2f aimPoint) {
    const float rad = angle * 3.14159265f / 180.f;   // 船头世界角 (与 armor 约定一致)
    for (auto& g : m_hardware.guns) {
        sf::Vector2f origin = g.mountPoint(hullOrigin());
        sf::Vector2f aimDir = aimPoint - origin;
        float len = std::sqrt(aimDir.x * aimDir.x + aimDir.y * aimDir.y);
        if (len > 0.001f) {
            float targetAng = std::atan2(aimDir.y, aimDir.x);
            g.trackTurret(dt, rad, targetAng);
        }
    }
}

TelemetrySnapshot::Feedback ShipPlayer::executeGun(const ShipCommand::FireGun& fg, float dt,
                                                     std::vector<Bullet>& bullets, int& bulletId) {
    bool fired = false;
    const float rad = angle * 3.14159265f / 180.f;   // 船头世界角
    for (auto& g : m_hardware.guns) {
        if (!g.isAligned()) continue;   // ★ ±15° 门控: 炮口指向已接近目标才开火 (跟踪已在 updateGunBarrels 完成)
        // 开火方向 = 炮口实际世界指向 (与炮管视觉一致), 而非精确瞄准点。
        sf::Vector2f aimDir = g.barrelWorldDir(rad);
        // Gun::tryFire 内部检查 isAlive()（含模块摧毁）; 炮口原点 = 挂架中心
        if (g.tryFire(dt, hullOrigin(), velocity, aimDir, bullets, bulletId))
            fired = true;
    }
    if (fired) {
        SoundEffectPlayer::getInstance().play("shoot", 20.f, 4.f);
    }
    return {"GUN", "FIRED"};
}

// ============================================================
// 反应堆执行
// ============================================================

TelemetrySnapshot::Feedback ShipPlayer::executeReactor(const ShipCommand::ReactorCmd& rc) {
    switch (rc.mode) {
    case ShipCommand::ReactorCmd::STARTUP:  m_propulsion.cmdStartup();  break;
    case ShipCommand::ReactorCmd::STANDBY:  m_propulsion.cmdStandby();  break;
    case ShipCommand::ReactorCmd::COMBAT:   m_propulsion.cmdCombat();   break;
    case ShipCommand::ReactorCmd::SHUTDOWN: m_propulsion.cmdShutdown(); break;
    case ShipCommand::ReactorCmd::DEPRESS:  m_propulsion.cmdDepress();  break;
    default: return {"REACTOR", "INVALID_MODE"};
    }
    return {"REACTOR", "ACCEPTED"};
}

// ============================================================
// 物理更新
// ============================================================

void ShipPlayer::updatePhysics(float dt) {
    // 引擎: 推力施加
    bool wPressed  = m_thrustActive;
    bool shiftHeld = m_shiftHeld;

    float totalMass = getTotalMass();

    float rad = angle * 3.14159265f / 180.f;
    sf::Vector2f forwardDir(std::cos(rad), std::sin(rad));

    EngineConsumption consumed = m_propulsion.update(
        dt, totalMass, m_fluid, wPressed, shiftHeld);

    fuelMass = m_fluid.getTotal(FluidType::Deut) + m_fluid.getTotal(FluidType::H2O);

    // ── 燃料消耗 → 实时移动质心 / 降低转动惯量（本帧推力即用最新质心/惯量）──
    {
        float cap = m_fluid.getCapacity(FluidType::Deut) + m_fluid.getCapacity(FluidType::H2O);
        float frac = (cap > 0.f) ? fuelMass / cap : 0.f;
        float cm; sf::Vector2f ccom; float cI;
        m_mass.evaluate(frac, cm, ccom, cI);
        setComLocal(ccom);
        setMomentOfInertia(cI);
    }

    // 同步 afterburner (引擎可能因过载保护或限幅衰减 k)
    m_cmdAfterburner = m_propulsion.getAfterburner();

    // 成员组
    if (consumed.crew_dmg > 0.f) {
        m_crewHP -= consumed.crew_dmg;
        if (m_crewHP < 0.f) m_crewHP = 0.f;
    }

    // 推力：在喷管尾缘施力（力臂 → 力矩）；无 Nozzle 模块 → 回退船中心
    float thrustN = m_propulsion.getThrust();
    if (thrustN > 0.f) {
        sf::Vector2f nPos, nDir;
        bool hasNozzle = computeNozzleAnchor(nPos, nDir);
        applyForceAt(forwardDir * thrustN, hasNozzle ? nPos : hullOrigin());
    }

    // 音效
    if (wPressed && thrustN > 0.f) {
        if (m_thrustHandle == -1) {
            m_thrustHandle = SoundEffectPlayer::getInstance().playLooped("thrust", 10.f, 1.f);
        }
    } else {
        if (m_thrustHandle != -1) {
            SoundEffectPlayer::getInstance().stopLooped(m_thrustHandle);
            m_thrustHandle = -1;
        }
    }

    // 尾焰
    m_propulsion.fillExhaustState(m_pendingExhaust);
    // 喷流出口宽度对齐喷管模块几何尾缘 (覆盖物理喷口半径 R_e; 无喷管 → 保持物理值)
    if (m_hardware.nozzleTailHalfWidth > 0.f)
        m_pendingExhaust.R_exit = m_hardware.nozzleTailHalfWidth;

    // 运动积分
    Body::update(dt);

    if (angularVelocity >  m_maxAngVel) angularVelocity =  m_maxAngVel;
    if (angularVelocity < -m_maxAngVel) angularVelocity = -m_maxAngVel;

    syncVisuals();

    // 尾焰位置（绑定到 Nozzle 模块尾缘; 无喷管模块 → 回退船中心 + 船尾向）
    sf::Vector2f nPos, nDir;
    if (!computeNozzleAnchor(nPos, nDir)) {
        nPos = hullOrigin();
        nDir = sf::Vector2f(-std::cos(rad), -std::sin(rad));
    }
    m_propulsion.setExhaustPosition(nPos, nDir);
}

void ShipPlayer::syncVisuals() {
    armor.SetPosition(hullOrigin());
    armor.SetVelocity(velocity);
    armor.SetRotation(angle + 90.f);
}

// 喷管尾缘世界锚点: 原点 = 尾缘中心, 外法向 = 尾缘轴向 (装甲局部 → 世界)
bool ShipPlayer::computeNozzleAnchor(sf::Vector2f& outPos, sf::Vector2f& outDir) const {
    if (m_hardware.nozzleModuleId < 0) return false;
    const sf::Vector2f& tl = m_hardware.nozzleTailLocal;
    const sf::Vector2f& ta = m_hardware.nozzleTailAxis;
    outPos = armor.LocalToWorld(tl);
    outDir = armor.LocalToWorld(tl + ta) - armor.LocalToWorld(tl);  // 平移抵消 → 纯旋转
    float len = std::hypot(outDir.x, outDir.y);
    if (len > 1e-4f) outDir /= len;
    return true;
}

// ============================================================
// snapshot
// ============================================================

TelemetrySnapshot ShipPlayer::snapshot() const {
    TelemetrySnapshot snap;

    const auto& t = m_propulsion.getTelemetry();

    snap.propellant_kg    = m_fluid.getTotal(FluidType::H2O);
    snap.maxPropellant_kg = m_fluid.getCapacity(FluidType::H2O);
    snap.fusionFuel_kg    = m_fluid.getTotal(FluidType::Deut);
    snap.maxFusionFuel_kg = m_fluid.getCapacity(FluidType::Deut);

    snap.throttle       = m_cmdThrottle;
    snap.afterburner    = m_cmdAfterburner;
    snap.thrust_N       = t.thrustForce;
    snap.exhaustVel_mps = t.exhaustVelocity;
    snap.massFlow_kgs   = t.massFlowRate;

    snap.accel_gees = t.acceleration / 9.8f;
    snap.speed_mps  = std::sqrt(velocity.x * velocity.x + velocity.y * velocity.y);
    snap.position   = position;
    snap.velocity   = velocity;

    snap.reactorMode          = m_propulsion.getModeName();
    snap.reactorTemp_keV      = t.currentTemp;
    snap.reactorPressure_MPa  = t.currentPressure * 1e-6f;
    snap.fusionPower_MW       = t.fusionPower * 1e-6f;
    snap.waterFlow_kgs        = t.waterFlow;
    snap.deutFlow_kgs         = t.fusionFuelFlow;
    snap.overloading          = t.overloading;

    int totalMissiles = 0;
    for (const auto& slot : m_hardware.magazines) totalMissiles += slot.mag.totalCount();
    snap.missileCount = totalMissiles;

    // 导弹逐弹型：遍历各弹架各槽（多槽混装 → 一弹型一状态）
    snap.missiles.clear();
    for (const auto& slot : m_hardware.magazines) {
        const MissileMagazine& mag = slot.mag;
        for (int i = 0; i < mag.getSlotCount(); ++i) {
            const MissileAmmoType* ammo = mag.getSlotAmmo(i);
            TelemetrySnapshot::MissileTypeStatus ms;
            ms.id       = ammo ? ammo->id   : "";
            ms.name     = ammo ? ammo->name : "";
            ms.count    = mag.getSlotCount(i);
            ms.capacity = mag.getSlotCapacity(i);
            snap.missiles.push_back(std::move(ms));
        }
    }

    // 多炮塔：每门主炮/近防炮 → TurretStatus（存活 + 每槽弹量）
    for (const auto& g : m_hardware.guns) {
        TelemetrySnapshot::TurretStatus ts;
        ts.alive = g.isAlive();
        for (int i = 0; i < g.getSlotCount(); ++i) {
            TelemetrySnapshot::SlotStatus ss;
            ss.ammo     = static_cast<float>(g.getAmmoCount(i));
            ss.capacity = static_cast<float>(g.getAmmoCapacity(i));
            ts.slots.push_back(ss);
        }
        snap.mainGuns.push_back(std::move(ts));
    }
    for (const auto& c : m_hardware.ciws) {
        TelemetrySnapshot::TurretStatus ts;
        ts.alive = c.isAlive();
        const Gun& g = c.getGun();
        for (int i = 0; i < g.getSlotCount(); ++i) {
            TelemetrySnapshot::SlotStatus ss;
            ss.ammo     = static_cast<float>(g.getAmmoCount(i));
            ss.capacity = static_cast<float>(g.getAmmoCapacity(i));
            ts.slots.push_back(ss);
        }
        snap.ciwsGuns.push_back(std::move(ts));
    }

    const Gun* gun = m_hardware.primaryGun();
    snap.bulletSpeed_mps = gun ? gun->getBulletSpeed() : 0.f;

    snap.crewHP    = m_crewHP;
    snap.maxCrewHP = m_maxCrewHP;

    snap.fuelLow   = (snap.propellant_kg / std::max(snap.maxPropellant_kg, 0.001f)) < 0.1f;
    snap.fusionLow = (snap.fusionFuel_kg / std::max(snap.maxFusionFuel_kg, 0.001f)) < 0.1f;

    return snap;
}

// ============================================================
// 渲染
// ============================================================

void ShipPlayer::draw(sf::RenderWindow& window) {
    if (ShipRenderer::isWireframe()) { armor.Draw(window); return; }

    // ── 炮管 (纯视觉, 无碰撞): 主炮 + CIWS, 根部=炮台挂架点 ──
    std::vector<BarrelRenderInfo> barrels;
    const float shipAng = angle * 3.14159265f / 180.f;   // 船头世界角
    for (const auto& g : m_hardware.guns) {
        BarrelRenderInfo b;
        b.root        = g.mountPoint(hullOrigin());
        b.dir         = g.barrelWorldDir(shipAng);
        b.length_m    = g.barrel().length_m;
        b.halfWidth_m = g.barrel().radius_m;
        b.moduleId    = g.boundModuleId();
        b.alive       = g.isAlive();
        barrels.push_back(b);
    }
    for (const auto& c : m_hardware.ciws) {
        BarrelRenderInfo b;
        b.root        = c.mountCenter(hullOrigin());   // CIWS 内部 Gun 未绑模块 → 根取 CIWS 模块中心
        b.dir         = c.getGun().barrelWorldDir(shipAng);
        b.length_m    = c.getGun().barrel().length_m;
        b.halfWidth_m = c.getGun().barrel().radius_m;
        b.moduleId    = c.boundModuleId();
        b.alive       = c.isAlive();
        barrels.push_back(b);
    }

    ShipRenderer::draw(window, armor, {}, {}, barrels);
}

void ShipPlayer::drawExhaust(sf::RenderWindow& window) {
    m_propulsion.drawExhaust(window);
}

void ShipPlayer::drawExhaustSplashes(sf::RenderWindow& window,
                                     const std::list<ShipEnemy>& enemies) const {
    std::vector<EnemySplashInfo> infos;
    for (const auto& enemy : enemies) {
        if (enemy.isDead()) continue;
        EnemySplashInfo info;
        info.center         = enemy.getPosition();
        info.aabb           = enemy.getHullAABB();
        info.facingAngleDeg = enemy.armor.GetRotation();
        infos.push_back(info);
    }
    m_propulsion.drawSplashes(window, infos);
}

// ============================================================
// 尾焰伤害
// ============================================================

void ShipPlayer::applyExhaustDamage(std::list<ShipEnemy>& enemies,
                                     std::list<Missile>& missiles, float deltaTime) {
    // 锥原点/锥轴与喷流视觉锚点一致 (尾缘); 无 Nozzle 模块 → 无尾焰伤害
    sf::Vector2f nPos, backDir;
    if (!computeNozzleAnchor(nPos, backDir)) return;

    std::vector<ArmorSystem*> eArmors;
    std::vector<sf::Vector2f> eVelocities;
    for (auto& e : enemies) {
        if (!e.isDead()) {
            eArmors.push_back(&e.armor);
            eVelocities.push_back(e.getVelocity());
        }
    }

    const auto& t = m_propulsion.getTelemetry();
    float jetPower = 0.5f * t.massFlowRate * t.exhaustVelocity * t.exhaustVelocity;
    float E_total = jetPower * deltaTime;

    // 引擎锥角 (小角度，tan θ ≈ θ rad)
    float halfRadO = m_propulsion.getTanO();
    float halfRadH = m_propulsion.getTanH();
    float diffRad  = halfRadH - halfRadO;
    float invDiff2 = (diffRad > 0.001f) ? 1.f / (diffRad * diffRad) : 1e6f;

    // ── 敌舰：射线采样 ──
    if (!eArmors.empty()) {
        AreaDamage::ProcessExhaust(nPos, backDir, halfRadO, halfRadH,
                                    jetPower, deltaTime,
                                    eArmors, eVelocities, m_particles);
    }

    // ── 导弹：锥角立体角 × O/H 加权 (与敌舰一致) ──
    float denom = 2.f * halfRadH * halfRadO;  // 锥角归一化 + z 轴衰减
    if (denom < 1e-9f) return;
    for (auto& m : missiles) {
        if (m.isDead() || m.ownerType != 1) continue;

        auto& mArmor = m.getArmor();
        float aRad = mArmor.GetRotation() * 3.14159265f / 180.f;
        float aCos = std::cos(aRad), aSin = std::sin(aRad);

        for (auto& plate : mArmor.GetPlates()) {
            if (plate.IsDestroyed()) continue;

            sf::Vector2f lc = (plate.localA + plate.localB) * 0.5f;
            sf::Vector2f wc = mArmor.LocalToWorld(lc);

            sf::Vector2f d = wc - nPos;
            float dist2 = d.x * d.x + d.y * d.y;
            if (dist2 < 1.f) dist2 = 1.f;
            float dist = std::sqrt(dist2);
            sf::Vector2f dn = d / dist;

            // 锥角检查 (用真实氢锥角)
            float cosToAxis = dn.x * backDir.x + dn.y * backDir.y;
            float alpha = std::acos(std::clamp(cosToAxis, -1.f, 1.f));
            if (alpha > halfRadH) continue;

            // O/H 加权 (与 ProcessExhaust 一致)
            float w;
            if (alpha <= halfRadO) {
                w = 1.0f;
            } else {
                float dAlpha = alpha - halfRadO;
                w = 1.0f / (1.0f + 100.f * dAlpha * dAlpha * invDiff2);
            }

            // 甲片法向量 (local → world)
            sf::Vector2f edge = plate.localB - plate.localA;
            sf::Vector2f ln(-edge.y, edge.x);
            float nl = std::sqrt(ln.x * ln.x + ln.y * ln.y);
            if (nl < 1e-9f) continue;
            ln /= nl;
            sf::Vector2f wn(ln.x * aCos - ln.y * aSin,
                            ln.x * aSin + ln.y * aCos);

            float facing = wn.x * dn.x + wn.y * dn.y;
            if (facing <= 0.f) continue;

            float projArea = plate.length * facing;
            // dmg computed but toughness channel removed; self-exhaust damage TBD
            (void)projArea;
        }
    }
}

// ============================================================
// 死亡判定
// ============================================================

bool ShipPlayer::isDead() const {
    // 乘员舱被摧毁 → 立即死亡（按 ModuleType 遍历，无字符串查找）
    for (int i = 0; i < armor.GetModuleCount(); ++i) {
        const auto* def = armor.GetModuleDef(i);
        if (def && def->type == ModuleType::Crew && armor.IsModuleDestroyed(i))
            return true;
    }

    // 所有攻击模块被摧毁 → 死亡
    bool anyAttackAlive = false;
    for (int i = 0; i < armor.GetModuleCount(); ++i) {
        if (armor.IsModuleDestroyed(i)) continue;
        const auto* def = armor.GetModuleDef(i);
        if (def && def->type == ModuleType::Attack) {
            anyAttackAlive = true;
            break;
        }
    }
    return !anyAttackAlive;
}

float ShipPlayer::getBulletSpeed() const {
    const Gun* gun = m_hardware.primaryGun();
    return gun ? gun->getBulletSpeed() : 1000.f;
}
