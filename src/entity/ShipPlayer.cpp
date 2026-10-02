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
        // 储罐容量作为反应堆初始燃料量 —— ★ 同类型【全舰求和】（并排罐组 = 一个 mount 出 N 个罐，
        //   取最后一个会只剩 1/N；与 getCapacity 的"设计总容量"同一口径）
        float deutCap = 0.f, h2oCap = 0.f;
        for (const auto& ts : m_hardware.tankSlots) {
            if (ts.def.fluid == FluidType::Deut)      deutCap += ts.def.capacity_kg;
            else if (ts.def.fluid == FluidType::H2O)  h2oCap += ts.def.capacity_kg;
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
    // ★ 动量轮默认值 0：玩家船装了 RCS ⇒ 姿控完全由喷口负责（无魔法轮兜底）。
    initMassModel(cfg, /*wheelDefaultNm=*/0.f);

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

    // ── 角加速度采样（刹车角距的数据源）──
    //   每 kAngAccelSampleSec 记一个 |Δω| / Δt（区间头尾的角速度差）；
    //   滑窗 kAngAccelSamples 个 = 1 s，取窗内最大值为"可用刹车角加速度"。
    //   ★ 放在 executeRotation 之后：本帧的 ω 此刻才定稿。
    m_angAccelTimer += dt;
    if (m_angAccelTimer >= kAngAccelSampleSec) {
        const float a = std::abs(angularVelocity - m_angVelSample) / m_angAccelTimer;
        m_angAccel[m_angAccelIdx] = a;
        m_angAccelIdx = (m_angAccelIdx + 1) % kAngAccelSamples;
        m_angVelSample = angularVelocity;
        m_angAccelTimer = 0.f;
    }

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

    // ★ 精度门：无转向需求且转速低于 kRotValveDeadband_dps → 不再发指令，
    //   否则会逐帧追落地残差（喷口量化/矢量耦合）⇒ RCS 常亮微喷。
    if (cmd.turnRequest == 0.f && std::abs(angularVelocity) < kRotValveDeadband_dps) alpha = 0.f;

    applyAttitudeTorque(alpha, dt);
    // 主发矢量：与姿控共用同一信号 α —— 升速/刹车段非零 ⇒ 喷管偏转，到目标转速 α→0 ⇒ 回中。
    const float rotCmd = (m_maxAngAccel > 1e-6f) ? (alpha / m_maxAngAccel) : 0.f;
    updateNozzleGimbal(rotCmd, dt);
    return {"ROTATION", "OK"};
}

// ============================================================
// 反应堆执行
// ============================================================

TelemetrySnapshot::Feedback ShipPlayer::executeReactor(const ShipCommand::ReactorCmd& rc) {
    // 平衡温度设定（可拖动条）：只改平衡温度基准，与模式互不影响
    if (rc.setEquilTemp)
        m_propulsion.setReactorEquilTemp(static_cast<double>(rc.equilTemp_keV));

    if (rc.mode == ShipCommand::ReactorCmd::NONE)
        return {"REACTOR", "ACCEPTED"};   // 仅改温度，无模式切换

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
        // ★ 施力点与方向均取自 exhaustAnchor（已含矢量偏转）⇒ 偏轴施力自动产生转向力矩。
        float thrustN = m_propulsion.getThrust();
        if (thrustN > 0.f) {
            sf::Vector2f nPos, nDir;
            exhaustAnchor(nPos, nDir);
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

    // 尾焰位置：与推力同一锚点（已含矢量偏转）⇒ 尾焰 / 伤害锥 / 遮挡一起跟随。
    if (!isWreck()) {
        sf::Vector2f nPos, nDir;
        exhaustAnchor(nPos, nDir);   // 无喷管 → 自动回退船体原点 + 船尾向
        m_propulsion.setExhaustPosition(nPos, nDir);
    }
}

// ============================================================
// snapshot
// ============================================================
// brakeDistDeg — 全力反转后还会多转多少度才停住
// ============================================================
// ★ α 取自【实测滑动窗】（见 executeCommand 里的采样），不碰任何硬件参数。
//   这样能自动把喷管矢量、RCS 权限、推力大小等全部算进去 —— 零重复实现。
// ★ 刻意不取 ShipEnemy::executeRotation 那套定变分（它还要算喷管换向段），
//   圆缘指示器要的是"大概会不会转过头"，不值得为此拖入数值积分。

float ShipPlayer::brakeDistDeg() const {
    const float w = angularVelocity;                 // deg/s
    if (std::abs(w) < 1e-3f) return 0.f;             // 视为静止：不需要刹车

    float aMax = 0.f;
    for (const float a : m_angAccel)
        if (a > aMax) aMax = a;
    // ★ 窗内没有有效 α 样本（稳态自转：Δω≡0，测不到减速能力）→ ω²/(2α) 会→∞，
    //   这里【不做除法也不返回 0】，而是返回哨兵 -1 = "不可用"，由渲染侧走 1s 兜底。
    if (aMax < kAngAccelMin_dps2) return -1.f;

    const float d = (w * w) / (2.f * aMax);          // ω² / (2α)
    return std::isfinite(d) ? d : -1.f;              // NaN/Inf → 同样哨兵
}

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

    snap.accel_gees   = t.acceleration / 9.8f;
    snap.speed_mps    = std::sqrt(velocity.x * velocity.x + velocity.y * velocity.y);
    snap.totalMass_kg = getTotalMass();   // Δv 读数用（结构 + 存活罐）
    snap.position     = position;
    snap.velocity     = velocity;

    // 姿态 / 角度盘（小地图圆缘）：指向 + 角速度 + 预测刹车角距
    snap.angle           = angle;
    snap.angularVelocity = angularVelocity;
    snap.brakeDist_deg   = brakeDistDeg();

    snap.reactorMode          = m_propulsion.getModeName();
    snap.reactorTemp_keV      = t.currentTemp;
    snap.reactorPressure_MPa  = t.currentPressure * 1e-6f;
    snap.fusionPower_MW       = t.fusionPower * 1e-6f;
    snap.fusionPowerDD_W      = t.fusionPowerDD;
    snap.fusionPowerDT_W      = t.fusionPowerDT;
    snap.fusionPowerDHe3_W    = t.fusionPowerDHe3;
    snap.waterFlow_kgs        = t.waterFlow;
    snap.deutFlow_kgs         = t.fusionFuelFlow;
    snap.overloading          = t.overloading;

    int totalMissiles = 0;
    for (const auto& slot : m_hardware.magazines) totalMissiles += slot.mag.totalCount();
    snap.missileCount = totalMissiles;
    snap.missileLaunchCapable = m_hardware.missileLaunchCapable();

    // 导弹逐弹型：遍历各弹架各槽（多槽混装 → 一弹型一状态）
    // ★ "选中"标记同样走选弹逻辑（selectedAmmo），标签才与实际会打出去的那枚一致。
    //   指针相等即命中：两边都取的是 magazines 里的同一个 MissileAmmoType。
    const MissileAmmoType* selASM = m_hardware.selectedAmmo(Mission::AntiShip);
    const MissileAmmoType* selInt = m_hardware.selectedAmmo(Mission::AntiMissile);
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
            ms.asmCandidate         = ammo && ammo->hasRole(Mission::AntiShip);
            ms.interceptorCandidate = ammo && ammo->hasRole(Mission::AntiMissile);
            ms.asmSelected          = (ammo && ammo == selASM);
            ms.interceptorSelected  = (ammo && ammo == selInt);
            snap.missiles.push_back(std::move(ms));
        }
    }

    // 武器组交战模式（UI 三态按钮的显示真源）
    for (int i = 0; i < kWeaponGroupCount; ++i)
        snap.weaponMode[i] = m_hardware.weaponModes[i];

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
