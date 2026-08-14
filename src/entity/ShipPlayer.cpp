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
    : Body(pos, vel, ShipDryMassKg(cfg), 0.f, 0.f)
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

    // ── 角运动 ──
    setAngularMode(AngularMode::Simulated);
    m_maxAngVel   = cfg.maxAngularVel_dps;
    m_maxAngAccel = cfg.angularAccel_dps2;
    // 1D 均匀杆: I = m_total × L²/12，L = 船长
    float L = (cfg.colliderH > cfg.colliderW) ? cfg.colliderH : cfg.colliderW;
    setShapeFactor(L * L / 12.f);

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
// executeCommand — 核心接口
// ============================================================

std::vector<TelemetrySnapshot::Feedback>
ShipPlayer::executeCommand(const ShipCommand& cmd, float dt,
                           std::vector<Bullet>& bullets,
                           std::list<Missile>& missiles,
                           std::list<ShipEnemy>& enemies,
                           int& bulletId) {
    (void)enemies;  // 不再直接扫描敌人，由 FireControl 管理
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

    // ── 主炮（所有存活炮齐射）──
    if (cmd.fireGun.active) {
        auto fb2 = executeGun(cmd.fireGun, dt, bullets, bulletId);
        if (!fb2.result.empty()) results.push_back(fb2);
    }

    // ── 核弹引爆（空格）──
    if (cmd.detonateNuke.active) {
        m_detonateNukeRequest = true;   // 由 PlayingState 消费并执行引爆
    }

    // ── 火控触发（读取 ShipCommand 的玩家意图 → FireControl）──
    if (cmd.launchASM.active) {
        m_fireControl.triggerASM();
    }
    if (cmd.launchNuke.active) {
        m_fireControl.triggerNuke();
    }

    // ── ★ 火控评估：每帧调用一次，直接 enqueue 拦截弹 ──
    //     拦截发射器按 Mission 解析（不再是 launcher[1] 索引约定）
    auto* kinSlot = m_hardware.slotByMission(LauncherDef::Mission::Interceptor);
    MissileLauncher* kinLauncher = kinSlot ? &kinSlot->launcher : nullptr;
    auto fcOrders = m_fireControl.evaluate(dt, missiles, position, velocity,
                                            kinLauncher);

    // ── CIWS（目标由 FireControl 分配, 所有存活炮台共享同一目标）──
    {
        bool anyEngaged = false;
        for (auto& ciws : m_hardware.ciws) {
            if (!ciws.isAlive()) continue;   // 炮台模块被摧毁 → 跳过
            ciws.update(dt, position, velocity, fcOrders.ciwsTarget, bullets, bulletId);
            anyEngaged = true;
        }
        if (anyEngaged && fcOrders.ciwsTarget) {
            results.push_back({"CIWS", "ENGAGED"});
        }
    }

    // ── 导弹发射（ASM + 核拦截弹）──
    {
        int totalLaunched = 0;

        // 对舰导弹 — 从 ASM 发射器
        auto* asmSlot = m_hardware.slotByMission(LauncherDef::Mission::AntiShip);
        if (fcOrders.launchASM && fcOrders.asmTarget && fcOrders.asmCount > 0) {
            if (asmSlot) {
                int n = launchFromLauncher(*asmSlot, dt, fcOrders.asmTarget,
                                           fcOrders.asmCount, missiles);
                m_fireControl.reportASMLaunched(n);
                totalLaunched += n;
            } else {
                // 本舰无 ASM 发射器 → 丢弃批次（防 pending 泄漏）
                m_fireControl.reportASMLaunched(fcOrders.asmCount);
            }
        }

        // 核拦截弹 — 驾束制导，从 beam-riding 发射器的弹药架
        auto* brSlot = m_hardware.slotWithBeamRiding();
        if (fcOrders.launchNuke && brSlot) {
            sf::Vector2f toTarget = fcOrders.nukeAimPoint - position;
            float len2 = toTarget.x * toTarget.x + toTarget.y * toTarget.y;
            auto& mag = brSlot->mag;
            if (len2 > 0.001f && mag.canSpend(1)) {
                LaunchCommand lc;
                lc.aimSource       = m_fireControl.nukeAimSource();  // ★ 驾束制导
                lc.navGain         = m_hardware.combat.nuke.navGain;
                lc.fuze            = FuzeMode::Proximity;
                lc.proxDist        = m_hardware.combat.nuke.proxDist;
                lc.contactStandoff = m_hardware.combat.nuke.contactStandoff;

                const MissileAmmoType& ammo = mag.getAmmoType();
                missiles.emplace_back(position, velocity, 0,
                                       nullptr, ammo, lc);
                mag.spend(1);
                totalLaunched++;
            }
        }

        if (totalLaunched > 0) {
            results.push_back({"MISSILE", "LAUNCHED"});
        }
    }

    // ── 拦截弹 FIFO 消费（每帧冷却到就发射）──
    if (kinSlot)
        kinSlot->launcher.update(dt, position, velocity, missiles);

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
    applyTorque(alpha * I);
    return {"ROTATION", "OK"};
}

// ============================================================
// 主炮执行（所有存活炮齐射）
// ============================================================

TelemetrySnapshot::Feedback ShipPlayer::executeGun(const ShipCommand::FireGun& fg, float dt,
                                                     std::vector<Bullet>& bullets, int& bulletId) {
    sf::Vector2f aimDir = fg.aimPoint - position;
    float len = std::sqrt(aimDir.x * aimDir.x + aimDir.y * aimDir.y);

    bool fired = false;
    if (len > 0.001f) {
        aimDir /= len;
        for (auto& g : m_hardware.guns) {
            // Gun::tryFire 内部检查 isAlive()（含模块摧毁）
            if (g.tryFire(dt, position, velocity, aimDir, bullets, bulletId))
                fired = true;
        }
    }
    if (fired) {
        SoundEffectPlayer::getInstance().play("shoot", 20.f, 4.f);
    }
    return {"GUN", "FIRED"};
}

// ============================================================
// launchFromLauncher — 从指定发射槽连续发射 count 发（按槽位 profile）
// ============================================================

int ShipPlayer::launchFromLauncher(ShipHardware::MissileSlot& slot, float dt,
                                   Body* target, int count,
                                   std::list<Missile>& missiles)
{
    if (!target || target->isDead()) return 0;
    if (!slot.launcher.isAlive()) return 0;

    LaunchCommand lc;
    lc.target          = target;
    lc.navGain         = slot.profile.navGain;
    lc.fuze            = slot.profile.fuze;
    lc.proxDist        = slot.profile.proxDist;
    lc.contactStandoff = slot.profile.contactStandoff;
    lc.isInterceptor   = slot.profile.isInterceptor;

    int launched = 0;
    for (int i = 0; i < count; ++i) {
        if (slot.launcher.tryLaunch(dt, position, velocity, target, lc, missiles)) {
            launched++;
        } else {
            break;  // 冷却中或弹药不足，停止尝试
        }
    }

    return launched;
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

    // 同步 afterburner (引擎可能因过载保护或限幅衰减 k)
    m_cmdAfterburner = m_propulsion.getAfterburner();

    // 成员组
    if (consumed.crew_dmg > 0.f) {
        m_crewHP -= consumed.crew_dmg;
        if (m_crewHP < 0.f) m_crewHP = 0.f;
    }

    // 推力
    float thrustN = m_propulsion.getThrust();
    applyForce(forwardDir * thrustN);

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

    // 运动积分
    Body::update(dt);

    if (angularVelocity >  m_maxAngVel) angularVelocity =  m_maxAngVel;
    if (angularVelocity < -m_maxAngVel) angularVelocity = -m_maxAngVel;

    syncVisuals();

    // 尾焰位置（由装配器记录的 Nozzle 模块身份，无字符串查找）
    int nid = m_hardware.nozzleModuleId;
    sf::Vector2f nPos = (nid >= 0) ? armor.GetModuleWorldCenter(nid) : position;
    sf::Vector2f nDir(-std::cos(rad), -std::sin(rad));
    m_propulsion.setExhaustPosition(nPos, nDir);
}

void ShipPlayer::syncVisuals() {
    armor.SetPosition(position);
    armor.SetVelocity(velocity);
    armor.SetRotation(angle + 90.f);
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
    snap.overloading          = t.overloading;

    int totalMissiles = 0;
    for (const auto& slot : m_hardware.missileSlots) totalMissiles += slot.mag.getCount();
    snap.missileCount    = totalMissiles;

    const Gun* gun = m_hardware.primaryGun();
    snap.bulletCount     = gun ? gun->getAmmoCount() : 0;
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
    m_propulsion.drawExhaust(window);
    if (ShipRenderer::isWireframe()) armor.Draw(window);
    else ShipRenderer::draw(window, armor);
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
    float rad = angle * 3.14159265f / 180.f;
    sf::Vector2f backDir(-std::cos(rad), -std::sin(rad));
    int nid = m_hardware.nozzleModuleId;
    if (nid < 0) return;

    sf::Vector2f nPos = armor.GetModuleWorldCenter(nid);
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
