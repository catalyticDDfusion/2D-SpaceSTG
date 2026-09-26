#include "ShipPlayer.h"
#include "core/Constants.h"   // Const::PI
#include "Bullet.h"
#include "Missile.h"
#include "../world/music.h"
#include "../world/effects.h"
#include "../world/exhaust.h"   // 尾焰伤害/声音统一出口 (thrustSoundActive)
#include <cmath>
#include <algorithm>

// ============================================================
// 构造
// ============================================================

ShipPlayer::ShipPlayer(const ShipConfig& cfg, sf::Vector2f pos, sf::Vector2f vel)
    : ShipEntity(cfg, pos, vel, /*ownerType=*/0)
{
    // ── 装配硬件：装甲几何 + 子系统模块 + 能力 + 交战规则 ──
    buildHardware(cfg, 0);

    // ── 流体系统：从 Tank 模块装配 ──
    assembleFluidTanks();

    // ── 引擎 ──
    if (m_hardware.hasEngine &&
        m_hardware.engine.type == EngineDef::Type::Fusion) {
        // 储罐容量作为反应堆初始燃料量
        float deutCap = 0.f, h2oCap = 0.f;
        for (const auto& ts : m_hardware.tankSlots) {
            if (ts.def.fluid == FluidType::Deut)      deutCap = ts.def.capacity_kg;
            else if (ts.def.fluid == FluidType::H2O)  h2oCap = ts.def.capacity_kg;
        }
        // 喷口出口直径 = 2 × 尾缘半宽 (Nozzle 模块几何, ShipHardware::Build 已按形状推导)
        const float exitDiameter = 2.f * m_hardware.nozzleTailHalfWidth;
        m_propulsion.init(m_hardware.engine.reactorVolume_m3,
                          m_hardware.engine.expansionRatio,
                          exitDiameter,
                          deutCap, h2oCap);
        // ★ 引擎绑定自身模块（被摧毁 → 引擎失能）
        m_propulsion.bindModule(&armor, m_hardware.engineModuleId);
    }

    // ── 角运动：刚体力学（质心 + 转动惯量来自质量模型）──
    initMassModel(cfg, /*wheelDefaultNm=*/1e8f);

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
// executeCommand — 设状态（物理阶段）
// ============================================================
// 只设置推进/旋转/反应堆意图 + 核弹请求；不开火。
// 开火（主炮/CIWS/拦截/导弹）在 prepareStep 之后由 fireWeapons 执行，
// 用当时的炮口位置（它就是本帧渲染的那个位姿）。

std::vector<TelemetrySnapshot::Feedback>
ShipPlayer::executeCommand(const ShipCommand& cmd, float dt) {
    std::vector<TelemetrySnapshot::Feedback> results;

    // ── 推进 ──
    m_thrustActive   = (cmd.thrustRequest > 0.f);  // W 键
    m_cmdThrottle    = cmd.throttleTarget;          // Z/X 键目标
    m_cmdAfterburner = cmd.afterburnerTarget;       // LShift/LCtrl 键目标 (k)
    m_shiftHeld      = cmd.shiftHeld;               // Shift 物理按下

    executeThrust();   // 纯副作用：把上面的油门/加力目标喂给引擎（无反馈，恒成功）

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
// 推进执行
// ============================================================

void ShipPlayer::executeThrust() {
    // 直接使用命令值，不额外 ramp（Z/X/Shift/Ctrl 已提供 1.0/s 速率）
    m_propulsion.setThrottle(m_cmdThrottle);
    m_propulsion.setAfterburner(m_cmdAfterburner);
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

    applyReactionWheelTorque(alpha);
    // 主发矢量：与转向同向偏转喷管（真几何：就地重建甲片）。松开 Q/E → 回中。
    // ★ 偏转指令 = 与动量轮【共用同一个信号】α（已 clamp 到 ±m_maxAngAccel）：
    //   按住 Q/E 未到目标转速 → α 非零 ⇒ 喷管偏转（升速段朝转向侧）；
    //   松开 Q/E（目标转速 0） → α 反向非零 ⇒ 喷管反偏参与刹车；
    //   ★ 到达目标转速（含升速到 maxAngVel / 刹车到 0）→ α→0 ⇒ 喷管回正，
    //     与动量轮同时松力 ⇒ 不再有"按住 Q/E 无限叠加转速"。
    //   α/α_max 归一化 ∈ [-1,1]，与 updateNozzleGimbal 入参同域。
    const float rotCmd = (m_maxAngAccel > 1e-6f) ? (alpha / m_maxAngAccel) : 0.f;
    updateNozzleGimbal(rotCmd, dt);
    return {"ROTATION", "OK"};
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
// 物理阶段准备
// ============================================================
// 帧序：引擎推力喂给(玩家专用) → 尾焰几何喂出。
// （位姿推进已拆出 → 帧末 ShipEntity::updateKinematics）

void ShipPlayer::prepareStep(float dt) {
    // 残骸：跳过“执行”部分（引擎/乘员/加力音/尾焰几何）。
    // 位姿惯性漂移/自转由帧末的 updateKinematics 照常推进（真空无阻力）。
    if (!isWreck()) {
        bool wPressed  = m_thrustActive;
        bool shiftHeld = m_shiftHeld;

        float totalMass = getTotalMass();

        // ── 引擎：推力/注水/crew 伤害 ──
        EngineConsumption consumed = m_propulsion.update(
            dt, totalMass, m_fluid, wPressed, shiftHeld);

        // 同步 afterburner (引擎可能因过载保护或限幅衰减 k)
        m_cmdAfterburner = m_propulsion.getAfterburner();

        if (consumed.crew_dmg > 0.f) {
            m_crewHP -= consumed.crew_dmg;
            if (m_crewHP < 0.f) m_crewHP = 0.f;
        }

        // 推力：在喷管尾缘施力（力臂 → 力矩）；无 Nozzle 模块 → 回退船中心。
        // ★ 跟随矢量偏转：施力点 = 摆动后的真实尾缘，方向 = 安装轴向再叠偏转角
        //   ⇒ 偏轴施力经 applyForceAt 的 r×F 自动产生转向力矩（转向更快靠的就是它）。
        float thrustN = m_propulsion.getThrust();
        if (thrustN > 0.f) {
            sf::Vector2f nPos, nDir;
            exhaustAnchor(nPos, nDir);   // 已含 gimbal；无喷管 → 回退船体原点 + 船尾向
            applyForceAt(-nDir * thrustN, nPos);   // nDir = 排焰方向 → 推力取反
        }

        // 音效：加力注水工质在流动(waterFlow>0)才响——纯巡航(按 W、无注水)不响
        float waterFlow = m_propulsion.getTelemetry().waterFlow;
        if (exhaust::thrustSoundActive(waterFlow)) {
            if (m_thrustHandle == -1) {
                m_thrustHandle = SoundEffectPlayer::getInstance().playLooped("thrust", 10.f, 1.f);
            }
        } else {
            if (m_thrustHandle != -1) {
                SoundEffectPlayer::getInstance().stopLooped(m_thrustHandle);
                m_thrustHandle = -1;
            }
        }
    }

    // 尾焰位置（绑定到 Nozzle 模块尾缘; 无喷管模块 → 回退船中心 + 船尾向）
    // ★ 与推力同锚点（computeNozzleAnchor 已含 gimbal）⇒ 尾焰、伤害锥、遮挡一起跟随偏转。
    if (!isWreck()) {
        sf::Vector2f nPos, nDir;
        exhaustAnchor(nPos, nDir);   // 无喷管 → 自动回退船尾向
        m_propulsion.setExhaustPosition(nPos, nDir);
    }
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
    // ★ "选中"标记同样走选弹逻辑（selectedAsmAmmo），标签才与实际会打出去的那枚一致。
    //   指针相等即命中：两边都取的是 magazines 里的同一个 MissileAmmoType。
    const MissileAmmoType* selAmmo = m_hardware.selectedAsmAmmo();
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
            ms.selected = (ammo && ammo == selAmmo);
            snap.missiles.push_back(std::move(ms));
        }
    }

    // 多炮塔：每门主炮/近防炮 → TurretStatus（存活 + 当前槽 + 每槽弹量/弹种名）
    for (const auto& g : m_hardware.guns) {
        TelemetrySnapshot::TurretStatus ts;
        ts.alive       = g.isAlive();
        ts.currentSlot = g.currentSlot();
        for (int i = 0; i < g.getSlotCount(); ++i) {
            TelemetrySnapshot::SlotStatus ss;
            ss.ammo     = static_cast<float>(g.getAmmoCount(i));
            ss.capacity = static_cast<float>(g.getAmmoCapacity(i));
            ss.name     = g.getAmmoType(i).name;
            ts.slots.push_back(ss);
        }
        snap.mainGuns.push_back(std::move(ts));
    }
    for (const auto& c : m_hardware.ciws) {
        TelemetrySnapshot::TurretStatus ts;
        ts.alive = c.isAlive();
        const Gun& g = c.getGun();
        ts.currentSlot = g.currentSlot();
        for (int i = 0; i < g.getSlotCount(); ++i) {
            TelemetrySnapshot::SlotStatus ss;
            ss.ammo     = static_cast<float>(g.getAmmoCount(i));
            ss.capacity = static_cast<float>(g.getAmmoCapacity(i));
            ss.name     = g.getAmmoType(i).name;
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
