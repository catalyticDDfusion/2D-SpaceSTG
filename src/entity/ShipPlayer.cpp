#include "ShipPlayer.h"
#include "core/Constants.h"   // Const::PI
#include "Bullet.h"
#include "Missile.h"
#include "core/audio/music.h"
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
    buildHardware(cfg, 0);

    assembleFluidTanks();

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

    m_maxCrewHP = cfg.crewHP;
    m_crewHP    = cfg.crewHP;
}


bool ShipPlayer::consumeDetonateNuke() {
    if (m_detonateNukeRequest) {
        m_detonateNukeRequest = false;
        return true;
    }
    return false;
}


std::vector<TelemetrySnapshot::Feedback>
ShipPlayer::executeCommand(const ShipCommand& cmd, float dt) {
    std::vector<TelemetrySnapshot::Feedback> results;

    m_thrustActive   = (cmd.thrustRequest > 0.f);  // W 键
    m_cmdThrottle    = cmd.throttleTarget;          // Z/X 键目标
    m_cmdAfterburner = cmd.afterburnerTarget;       // LShift/LCtrl 键目标 (k)
    m_shiftHeld      = cmd.shiftHeld;               // Shift 物理按下

    executeThrust();   // 纯副作用：把上面的油门/加力目标喂给引擎（无反馈，恒成功）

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

    if (cmd.detonateNuke.active) {
        m_detonateNukeRequest = true;   // 由 PlayingState 消费并执行引爆
    }

    if (cmd.reactor.active) {
        auto fb4 = executeReactor(cmd.reactor);
        if (!fb4.result.empty()) results.push_back(fb4);
    }

    return results;
}


void ShipPlayer::executeThrust() {
    m_propulsion.setThrottle(m_cmdThrottle);
    m_propulsion.setAfterburner(m_cmdAfterburner);
}


TelemetrySnapshot::Feedback ShipPlayer::executeRotation(const ShipCommand& cmd, float dt) {
    // turnRequest ∈ [-1, 1] → 目标角速度
    float targetAngVel = cmd.turnRequest * m_maxAngVel;
    float error = targetAngVel - angularVelocity;

    float alpha = (dt > 1e-6f) ? error / dt : error * 1e6f;
    if (alpha >  m_maxAngAccel) alpha =  m_maxAngAccel;
    if (alpha < -m_maxAngAccel) alpha = -m_maxAngAccel;

    if (cmd.turnRequest == 0.f && std::abs(angularVelocity) < kRotValveDeadband_dps) alpha = 0.f;

    applyAttitudeTorque(alpha, dt);
    // 主发矢量：与姿控共用同一信号 α —— 升速/刹车段非零 ⇒ 喷管偏转，到目标转速 α→0 ⇒ 回中。
    const float rotCmd = (m_maxAngAccel > 1e-6f) ? (alpha / m_maxAngAccel) : 0.f;
    updateNozzleGimbal(rotCmd, dt);
    return {"ROTATION", "OK"};
}


TelemetrySnapshot::Feedback ShipPlayer::executeReactor(const ShipCommand::ReactorCmd& rc) {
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


void ShipPlayer::prepareStep(float dt) {
    if (!isWreck()) {
        bool wPressed  = m_thrustActive;
        bool shiftHeld = m_shiftHeld;

        float totalMass = getTotalMass();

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

float ShipPlayer::brakeDistDeg() const {
    const float w = angularVelocity;                 // deg/s
    if (std::abs(w) < 1e-3f) return 0.f;             // 视为静止：不需要刹车

    float aMax = 0.f;
    for (const float a : m_angAccel)
        if (a > aMax) aMax = a;
    // ★ 窗内没有有效 α 样本（稳态自转：Δω≡0，测不到减速能力）→ ω²/(2α) 会→∞，
    //   这里【不做除法也不返回 0】，而是返回哨兵 -1 = "不可用"，由渲染侧走 1s 兜底。
    if (aMax < kAngAccelMin_dps2) return -1.f;

    const float d = (w * w) / (2.f * aMax);
    return std::isfinite(d) ? d : -1.f;              // NaN/Inf → 同样哨兵
}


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
    for (const auto& v : m_hardware.vlsLaunchers)  totalMissiles += v.totalRounds();
    snap.missileCount = totalMissiles;
    snap.missileLaunchCapable = m_hardware.missileLaunchCapable();

    // 导弹逐弹型：遍历各弹架各槽 + 垂发坑位（多槽/多坑混装 → 一弹型一状态）
    // ★ "选中"标记同样走选弹逻辑（selectedAmmo），标签才与实际会打出去的那枚一致。
    const MissileAmmoType* selASM = m_hardware.selectedAmmo(Mission::AntiShip);
    const MissileAmmoType* selInt = m_hardware.selectedAmmo(Mission::AntiMissile);
    auto isSel = [](const MissileAmmoType* sel, const char* id) {
        return sel && sel->id && id && std::strcmp(sel->id, id) == 0;
    };
    auto pushType = [&](const MissileAmmoType* ammo, int count, int cap) {
        TelemetrySnapshot::MissileTypeStatus ms;
        ms.id       = ammo ? ammo->id   : "";
        ms.name     = ammo ? ammo->name : "";
        ms.count    = count;
        ms.capacity = cap;
        ms.asmCandidate         = ammo && ammo->hasRole(Mission::AntiShip);
        ms.interceptorCandidate = ammo && ammo->hasRole(Mission::AntiMissile);
        ms.asmSelected          = isSel(selASM, ms.id);
        ms.interceptorSelected  = isSel(selInt, ms.id);
        snap.missiles.push_back(std::move(ms));
    };

    snap.missiles.clear();
    for (const auto& slot : m_hardware.magazines) {
        const MissileMagazine& mag = slot.mag;
        for (int i = 0; i < mag.getSlotCount(); ++i) {
            const MissileAmmoType* ammo = mag.getSlotAmmo(i);
            pushType(ammo, mag.getSlotCount(i), mag.getSlotCapacity(i));
        }
    }
    // 垂发：同弹种按池聚合后并入同一张表（HUD 与选弹共用）
    for (const auto& v : m_hardware.vlsLaunchers) {
        for (int i = 0; i < v.cellCount(); ++i) {
            const VlsLauncher::Cell& c = v.cell(i);
            const MissileAmmoType* ammo = v.cellAmmo(i);
            if (c.count <= 0 || !ammo || !ammo->id) continue;
            auto it = std::find_if(snap.missiles.begin(), snap.missiles.end(),
                                   [&](const TelemetrySnapshot::MissileTypeStatus& t) {
                                       return t.id && std::strcmp(t.id, ammo->id) == 0;
                                   });
            if (it != snap.missiles.end()) {
                it->count    += c.count;
                it->capacity += c.capacity;
            } else {
                pushType(ammo, c.count, c.capacity);
            }
        }
    }

    // ── 弹药池：垂发（VLS 坑位）/ 水平（弹药架）分别按弹种聚合 ──
    //   返回池下标：同弹种并入已有池，不再按模块拆分（HUD 一行一弹种）。
    //   角色标签在建池时一次写入（与 MissileTypeStatus 同一判据），HUD 不再逐行查找。
    auto poolIndex = [](std::vector<TelemetrySnapshot::MissilePoolStatus>& pools,
                        const MissileAmmoType* ammo) {
        for (std::size_t i = 0; i < pools.size(); ++i)
            if (pools[i].id && std::strcmp(pools[i].id, ammo->id) == 0)
                return i;
        TelemetrySnapshot::MissilePoolStatus p;
        p.id   = ammo->id;
        p.name = ammo->name;
        p.asmCandidate         = ammo->hasRole(Mission::AntiShip);
        p.interceptorCandidate = ammo->hasRole(Mission::AntiMissile);
        pools.push_back(p);
        return pools.size() - 1;
    };

    snap.vlsPools.clear();
    for (const auto& v : m_hardware.vlsLaunchers) {
        const bool alive = v.isAlive();
        for (int i = 0; i < v.cellCount(); ++i) {
            const MissileAmmoType* ammo = v.cellAmmo(i);
            if (!ammo || !ammo->id) continue;
            const VlsLauncher::Cell& c = v.cell(i);
            TelemetrySnapshot::MissilePoolStatus& p = snap.vlsPools[poolIndex(snap.vlsPools, ammo)];
            p.capacity += c.capacity;
            if (alive) p.rounds    += c.count;
            else       p.destroyed += c.capacity;
        }
    }

    snap.horizontalPools.clear();
    for (const auto& slot : m_hardware.magazines) {
        const MissileMagazine& mag = slot.mag;
        const bool alive = mag.isAlive();
        for (int i = 0; i < mag.getSlotCount(); ++i) {
            const MissileAmmoType* ammo = mag.getSlotAmmo(i);
            if (!ammo || !ammo->id) continue;
            const int cap = mag.getSlotCapacity(i);
            TelemetrySnapshot::MissilePoolStatus& p =
                snap.horizontalPools[poolIndex(snap.horizontalPools, ammo)];
            p.capacity += cap;
            if (alive) p.rounds    += mag.getSlotCount(i);
            else       p.destroyed += cap;
        }
    }

    // 待发：待发架是【水平发射管】的队列（垂发即时出筒、没有待发架），
    //   所以只落到水平池；弹种 id 相同才算一条。
    for (const auto& cmd : fireControl().pendingRack()) {
        if (!cmd.missileId) continue;
        for (auto& p : snap.horizontalPools)
            if (p.id && std::strcmp(p.id, cmd.missileId) == 0) ++p.queued;
    }

    // 选中态：与 MissileTypeStatus 同源（selectedAmmo），落到对应弹种的池行
    auto markSelected = [&](std::vector<TelemetrySnapshot::MissilePoolStatus>& pools) {
        for (auto& p : pools) {
            p.asmSelected         = isSel(selASM, p.id);
            p.interceptorSelected = isSel(selInt, p.id);
        }
    };
    markSelected(snap.vlsPools);
    markSelected(snap.horizontalPools);

    // 模块实例表：id 即 armor moduleId；对称对共享 pairId。
    snap.modules.clear();
    snap.modules.reserve(static_cast<size_t>(armor.GetModuleCount()));
    for (int i = 0; i < armor.GetModuleCount(); ++i) {
        TelemetrySnapshot::ModuleStatus ms;
        ms.id = i;
        if (i < static_cast<int>(m_hardware.moduleInstances.size())) {
            const auto& mi = m_hardware.moduleInstances[static_cast<size_t>(i)];
            ms.pairId   = mi.pairId;
            ms.mirrored = mi.mirrored;
        } else {
            ms.pairId = i;
        }
        if (const ModuleDef* def = armor.GetModuleDef(i))
            ms.name = def->name.c_str();
        snap.modules.push_back(ms);
    }

    // 倾斜发射器分组：一组 = 一个对称对（组尾开关的落点）
    snap.railGroups.clear();
    for (int g = 0; g < m_hardware.railGroupCount(); ++g) {
        const auto& rg = m_hardware.railGroups[static_cast<size_t>(g)];
        TelemetrySnapshot::RailGroupStatus gs;
        gs.id      = g;
        gs.pairId  = rg.pairId;
        gs.name    = rg.name;
        gs.enabled = rg.enabled;
        snap.railGroups.push_back(gs);
    }

    // 倾斜发射器：逐发射架（HUD 按 groupId 归组、按 modules[].pairId 组对）
    snap.railLaunchers.clear();
    for (int i = 0; i < static_cast<int>(m_hardware.railLaunchers.size()); ++i) {
        const auto& r = m_hardware.railLaunchers[static_cast<size_t>(i)];
        TelemetrySnapshot::RailAmmoStatus rs;
        rs.moduleId    = r.boundModuleId();
        rs.groupId     = (i < static_cast<int>(m_hardware.railGroupOfLauncher.size()))
                             ? m_hardware.railGroupOfLauncher[static_cast<size_t>(i)]
                             : -1;
        rs.rounds      = r.rounds();
        rs.capacity    = r.capacity();
        rs.reloads     = r.reloadsLeft();
        rs.reloadsMax  = r.reloadsMax();
        rs.alive       = r.isAlive();
        rs.reloading   = r.isReloading();
        rs.reloadProgress = r.reloadProgress01();
        snap.railLaunchers.push_back(rs);
    }

    for (int i = 0; i < kWeaponGroupCount; ++i)
        snap.weaponMode[i] = m_hardware.weaponModes[i];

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


bool ShipPlayer::isDead() const {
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
