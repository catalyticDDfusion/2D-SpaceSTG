#include "ShipEntity.h"
#include "core/Constants.h"   // Const::PI
#include "../world/ShipRenderer.h"
#include "../world/SimpleExhaustRenderer.h"   // RCS 尾焰（与主发共用形状工厂）
#include "../world/music.h"    // SoundEffectPlayer (开火音, 仅玩家播)
#include "../world/Nagv.h"     // predictiveInterceptVector (mode1 逐炮现算提前量)
#include <cmath>
#include <algorithm>   // std::clamp

// ============================================================
// 构造：完成 FireControl 阵营初始化；其余装配由子类 ctor 经助手完成
// ============================================================

ShipEntity::ShipEntity(const ShipConfig& cfg, sf::Vector2f pos, sf::Vector2f vel, int ownerType)
    : Body(pos, vel, 1.f, 0.f)            // dryMass 由质量模型覆盖；推进剂由储罐提供
    , m_fireControl(ownerType, cfg.combat)
{
    m_ownerType    = ownerType;
    m_fireAlignDeg = cfg.combat.gunAlignTolerance_deg;
}

void ShipEntity::buildHardware(const ShipConfig& cfg, int ownerType) {
    ShipHardware::Build(m_hardware, armor, cfg, ownerType);
    m_rcs.init(&m_hardware.rcsNozzles, &m_fluid, &armor);
    initNozzleGimbal();   // 几何已就绪 → 采集喷管甲片顶点（相对枢轴）
    // 核爆冲量传递路径：甲片 → 本船 Body（线冲量 Δv=J/M + 角冲量 Δω=(r×J)/I）。
    armor.onImpulse = [this](sf::Vector2f J, sf::Vector2f p) { applyImpulseAt(J, p); };
}

void ShipEntity::assembleFluidTanks() {
    for (const auto& ts : m_hardware.tankSlots) {
        int id = m_fluid.addTank(ts.def.fluid, ts.def.capacity_kg,
                                 ts.def.priority, ts.def.reserveFraction,
                                 ts.localPos);
        m_fluid.bindTankModule(id, &armor, ts.moduleId);
    }
}

// ── 质量模型：结构属性（装甲+残余）+ 存活燃料聚合 → 质心/惯量（"干质量"退役）──
// 动量轮 = 固定扭矩源(N·m)。角加速度由 α = τ/I 决定（I 随燃料变 → 船越轻转越快）。
void ShipEntity::initMassModel(const ShipConfig& cfg, float wheelDefaultNm) {
    setAngularMode(AngularMode::Simulated);
    m_maxAngVel   = cfg.maxAngularVel_dps;
    m_maxAngAccel = cfg.angularAccel_dps2;
    dryMass = m_mass.build(armor.GetPlates(), cfg.structureMass_kg);   // 甲片表 = 质量真源
    recomputeMassFromFuel();       // 初始满罐 → 推满载质心/惯量
    // 配置显式给出 reactionWheelTorque_Nm 则以其为准，否则用调用方给的阵营默认。
    // ★ 装了 RCS 的船（hasRcs）全程不读 m_wheelTorque —— 玩家默认已置 0（见 ShipPlayer ctor）。
    m_wheelTorque = (cfg.reactionWheelTorque_Nm > 0.f)
        ? cfg.reactionWheelTorque_Nm
        : wheelDefaultNm;
}

// ============================================================
// 运动学推进（两舰逐字共享，每 tick 末统一调用）
// ============================================================
// 1) 燃料消耗/储罐损毁 → 实时移动质心 / 降低转动惯量（权威量来自 FluidSystem）
// 2) 运动学积分 (Body::commitStep)
// 3) 装甲世界态同步
// 子类 prepareStep 在物理阶段把【引擎推力喂给】与【尾焰几何喂出】做完 ——
// 两者读的都是推进前的状态（= 本帧渲染用的那一份），故不必关心调用序。

void ShipEntity::recomputeMassFromFuel() {
    // 权威量直取：存活罐的质量/质心/绕质心惯量（唯一求和见 FluidSystem::getMassAggregate）
    const FluidSystem::MassAggregate fa = m_fluid.getMassAggregate();
    fuelMass = fa.mass;
    const ShipMassModel::MassProperties mp =
        m_mass.evaluate(dryMass, fa.mass, fa.centroid, fa.inertia);
    setComLocal(mp.com);
    setMomentOfInertia(mp.inertia);
}

void ShipEntity::syncVisuals() {
    armor.SetPosition(hullOrigin());
    armor.SetVelocity(velocity);
    armor.SetRotation(angle + 90.f);
    armor.SetCenterOfMassLocal(getComLocal());
}

// 出生定向：直写 Body::angle（public，Body.h「子类/友元可读写」段）+ 同步装甲世界位姿。
// 必须 sync：装甲位姿由 hullOrigin()/angle 推导，不 sync 则首帧渲染/碰撞用的是旧位姿。
// 玩家船构造函数不调 syncVisuals，此处顺带补上其出生位姿。
void ShipEntity::setSpawnAngle(float deg) {
    angle = deg;
    syncVisuals();
}

void ShipEntity::updateKinematics(float dt) {
    recomputeMassFromFuel();
    Body::commitStep(dt);
    syncVisuals();
}


std::vector<TelemetrySnapshot::Feedback>
ShipEntity::fireWeapons(const ShipCommand& cmd, float dt,
                        std::vector<Bullet>& bullets,
                        std::list<Missile>& missiles,
                        int& bulletId) {
    std::vector<TelemetrySnapshot::Feedback> results;

    const float shipAng = angle * Const::PI / 180.f;   // 船头世界角 (与 armor 约定一致)
    const float tolRad  = m_fireAlignDeg * (Const::PI / 180.f);

    if (cmd.gun.selectSlot >= 0) {
        for (auto& g : m_hardware.guns) g.selectSlot(cmd.gun.selectSlot);
    }
    if (cmd.missile.selectAmmoId)        m_hardware.selectAsmAmmo(cmd.missile.selectAmmoId);
    if (cmd.missile.selectInterceptorId) m_hardware.selectInterceptorAmmo(cmd.missile.selectInterceptorId);
    if (cmd.weaponMode.group >= 0 && cmd.weaponMode.group < kWeaponGroupCount)
        m_hardware.setMode(static_cast<WeaponGroup>(cmd.weaponMode.group), cmd.weaponMode.mode);

    const EngageMode gunMode  = m_hardware.modeOf(WeaponGroup::Gun);
    const EngageMode ciwsMode = m_hardware.modeOf(WeaponGroup::Ciws);

    bool mainFired = false;
    if (cmd.gun.fireControl && gunMode != EngageMode::Off) {
        for (auto& g : m_hardware.guns) {
            if (gunMode == EngageMode::Auto) g.advanceToUsableSlot();   // 打空自动换弹种
            sf::Vector2f aimDir;
            bool haveAim = false;
            if (cmd.gun.mode == 1) {
                aimDir = predictiveInterceptVector(
                    g.mountPoint(hullOrigin()), velocity,
                    cmd.gun.aimPos, cmd.gun.targetVel, g.getBulletSpeed());
                haveAim = (aimDir.x != 0.f || aimDir.y != 0.f);
            } else {
                aimDir = cmd.gun.aimPos - g.mountPoint(hullOrigin());
                haveAim = (aimDir.x * aimDir.x + aimDir.y * aimDir.y) > 1e-6f;
            }
            if (!haveAim) continue;
            g.trackTurret(dt, shipAng, std::atan2(aimDir.y, aimDir.x), tolRad);
        }

        // 开火: 扣扳机(cmd.gun.fire) 且 对准(≤容差)才放; 沿炮口实际指向, 与视觉一致
        if (cmd.gun.fire) {
            for (auto& g : m_hardware.guns) {
                if (!g.isAligned()) continue;
                sf::Vector2f fireDir = g.barrelWorldDir(shipAng);

                // 定时引信装订时间（仅带战斗部的弹种用；无弹头 → 死值 0）：
                //   mode1 = 预瞄解算的命中时间（|拦截向量| = 弹速 × t，见 Nagv）
                //   mode0 = 炮口 → 瞄准点距离 / 弹速（手动直射）
                float fuseT = 0.f;
                if (const AmmoType* at = g.getAmmoTypePtr(); at && at->warhead()) {
                    const float vBullet = g.getBulletSpeed();
                    if (cmd.gun.mode == 1) {
                        const sf::Vector2f iv = predictiveInterceptVector(
                            g.mountPoint(hullOrigin()), velocity,
                            cmd.gun.aimPos, cmd.gun.targetVel, vBullet);
                        fuseT = std::sqrt(iv.x * iv.x + iv.y * iv.y) / vBullet;
                    } else {
                        const sf::Vector2f muzzle =
                            g.mountPoint(hullOrigin()) + fireDir * g.barrel().length_m;
                        const sf::Vector2f d = cmd.gun.aimPos - muzzle;
                        fuseT = std::sqrt(d.x * d.x + d.y * d.y) / vBullet;
                    }
                }

                if (g.tryFire(dt, hullOrigin(), velocity, fireDir, bullets, bulletId, fuseT))
                    mainFired = true;
            }
            if (mainFired)
                results.push_back({"GUN", "FIRED"});
        }
    }
    if (mainFired && m_ownerType == 0) {
        SoundEffectPlayer::getInstance().play("shoot", 20.f, 4.f);
    }

    if (cmd.launchASM.active)  m_fireControl.triggerASM(cmd.launchASM.count);
    if (cmd.launchNuke.active) m_fireControl.triggerNuke();

    auto fcOrders = m_fireControl.evaluate(dt, missiles, position, velocity, m_hardware);

    {
        bool anyEngaged = false;
        for (auto& ciws : m_hardware.ciws) {
            if (!ciws.isAlive()) continue;
            if (ciwsMode == EngageMode::Off) continue;   // 关闭 → 近防炮不开火
            if (ciwsMode == EngageMode::Auto) ciws.getGun().advanceToUsableSlot();
            ciws.update(dt, hullOrigin(), velocity, shipAng,
                        fcOrders.ciwsTarget, bullets, bulletId);
            anyEngaged = true;
        }
        if (anyEngaged && fcOrders.ciwsTarget)
            results.push_back({"CIWS", "ENGAGED"});
    }

    {
        int totalQueued = 0;

        if (fcOrders.launchASM && fcOrders.asmTarget && fcOrders.asmCount > 0) {
            MissileMagazine* mag = nullptr;
            const int slotIdx = m_hardware.pickSlot(Mission::AntiShip, 1, &mag);
            const MissileAmmoType* ammo = mag ? mag->getSlotAmmo(slotIdx) : nullptr;
            if (ammo) {
                // ★ 只下发任务与点名弹种；导引率/引信/近炸距离是弹种配置，发射时由弹自读。
                for (int i = 0; i < fcOrders.asmCount; ++i) {
                    LaunchCommand lc;
                    lc.target    = fcOrders.asmTarget;
                    lc.mission   = Mission::AntiShip;
                    lc.missileId = ammo->id;
                    m_hardware.asmQueue.push_back(lc);
                }
                m_fireControl.reportASMLaunched(fcOrders.asmCount);
                totalQueued += fcOrders.asmCount;
            } else {
                m_fireControl.reportASMLaunched(fcOrders.asmCount);
            }
        }

        // 驾束核弹 — 入 asmQueue（beam-riding 弹架）
        // ★ 走弹架能力（canBeamRiding）而非任务选弹：无实体目标 → 不制导，
        //   且 resolveProximityFuse 需要 m_target（无目标直接 false）→ 引信值无读取点；
        //   引爆走空格（PlayingState::detonateBeamNukes）。
        //   因此这里只给"驾束指向源 + 弹种"两项，其余留 LaunchCommand 兜底值。
        if (fcOrders.launchNuke) {
            if (const MissileMagazine* mag = m_hardware.findBeamRidingMagazine()) {
                const MissileAmmoType* ammo = mag->getSlotAmmo(0);   // 驾束弹架首槽（弹种由数据决定）
                LaunchCommand lc;
                lc.aimSource       = m_fireControl.nukeAimSource();  // ★ 驾束制导
                lc.missileId       = ammo ? ammo->id : nullptr;
                m_hardware.asmQueue.push_back(lc);
                totalQueued++;
            }
        }

        if (totalQueued > 0)
            results.push_back({"MISSILE", "LAUNCHED"});
    }

    m_hardware.updateLaunchers(dt, hullOrigin(), velocity, missiles);
    m_hardware.updateRailLaunchers(dt, hullOrigin(), velocity, shipAng, tolRad, missiles);

    return results;
}

// ============================================================
// 渲染：炮管 (纯视觉, 无碰撞) + 船体（两舰逐字共享）
// ============================================================

void ShipEntity::draw(sf::RenderWindow& window, ShipRenderStyle style) {
    if (ShipRenderer::isWireframe()) { armor.Draw(window); return; }

    std::vector<BarrelRenderInfo> barrels;
    m_hardware.collectBarrels(barrels, hullOrigin(), angle);

    ShipRenderer::draw(window, armor, {}, {}, barrels, isWreck(), style);
}


float ShipEntity::getBulletSpeed() const {
    const Gun* gun = m_hardware.primaryGun();
    return gun ? gun->getBulletSpeed() : 1000.f;
}

// 喷管尾缘世界锚点：原点 = 尾缘中心，外法向 = 尾缘轴向（装甲局部 → 世界），已含矢量偏转。
// 偏转算式与 updateNozzleGimbal 写回甲片的一致 ⇒ 锚点即本帧渲染/碰撞看到的那点。
bool ShipEntity::computeNozzleAnchor(sf::Vector2f& outPos, sf::Vector2f& outDir) const {
    if (m_hardware.nozzleModuleId < 0) return false;

    const sf::Vector2f& tl = m_hardware.nozzleTailLocal;
    const sf::Vector2f& ta = m_hardware.nozzleTailAxis;

    // 绕枢轴刚体旋转（偏转 0 时恒等于 tl / ta）
    const float rad = m_gimbalAngleDeg * Const::PI / 180.f;
    const float c = std::cos(rad), s = std::sin(rad);
    const sf::Vector2f rel  = tl - m_nozzlePivotLocal;
    const sf::Vector2f tail = m_nozzlePivotLocal +
                              sf::Vector2f(rel.x * c - rel.y * s, rel.x * s + rel.y * c);
    const sf::Vector2f axis(ta.x * c - ta.y * s, ta.x * s + ta.y * c);

    outPos = armor.LocalToWorld(tail);
    outDir = armor.LocalToWorld(tail + axis) - armor.LocalToWorld(tail);  // 平移抵消 → 纯旋转
    const float len = std::hypot(outDir.x, outDir.y);
    if (len > 1e-4f) outDir /= len;
    return true;
}

void ShipEntity::exhaustAnchor(sf::Vector2f& outPos, sf::Vector2f& outDir) const {
    if (computeNozzleAnchor(outPos, outDir)) return;
    const float rad = angle * Const::PI / 180.f;
    outPos = hullOrigin();
    outDir = sf::Vector2f(-std::cos(rad), -std::sin(rad));
}

// ============================================================
// 姿控力矩（玩家/敌舰共用；RCS 算法在 RcsSystem，未装 RCS 退回动量轮）
// ============================================================

float ShipEntity::attitudeTorqueMax(float sign) const {
    if (!m_hardware.hasRcs) return m_wheelTorque;   // 未装 RCS → 固定扭矩源
    return m_rcs.torqueMax(sign, getComLocal());
}

void ShipEntity::applyAttitudeTorque(float alphaDeg, float dt) {
    const float tauReq = alphaDeg * (Const::PI / 180.f) * getMomentOfInertia();

    if (!m_hardware.hasRcs) {
        applyTorque(std::clamp(tauReq, -m_wheelTorque, m_wheelTorque));
        return;
    }
    // 推进：RcsSystem 选组点火并抽工质；刚体效应由本层施加，尾焰由本层提交（执行层不碰渲染）。
    // ★ 实体只转交指令，不自判 —— 关阀判定在 RcsSystem（见其 apply）。
    const RcsSystem::Result r = m_rcs.apply(tauReq, dt, getComLocal());
    applyForce(r.netForce);
    applyTorque(r.torque_Nm);
    if (m_exhaustFx)
        for (const auto& p : m_rcs.plumes())
            m_exhaustFx->submit(MakeTrapezoidPlume(p.pos, p.dir, p.halfWidth));
}


// 采集喷管甲片顶点（相对枢轴）。顺序 = AddModulePlates 的边顺序，ShipRenderer 重建多边形依赖此。
void ShipEntity::initNozzleGimbal() {
    m_nozzleRelVerts.clear();
    m_gimbalAngleDeg = m_gimbalBuiltDeg = 0.f;   // 初始几何 = 安装朝向（偏转 0）
    if (m_hardware.nozzleModuleId < 0) return;

    m_nozzlePivotLocal = m_hardware.nozzlePivotLocal;
    for (const auto& p : armor.GetPlates())
        if (p.moduleId == m_hardware.nozzleModuleId)
            m_nozzleRelVerts.push_back(p.localA - m_nozzlePivotLocal);
}

// 偏转：目标角 = −turnRequest × 半角上限，按 gimbalRate_dps 限速逼近；turnRequest=0 → 回中。
// 角度变化才重建几何（静止时零开销）。
void ShipEntity::updateNozzleGimbal(float turnRequest, float dt) {
    if (m_nozzleRelVerts.empty()) return;

    const EngineDef& e = m_hardware.engine;
    const float target = -std::clamp(turnRequest, -1.f, 1.f) * e.gimbalLimit_deg;
    const float step   = e.gimbalRate_dps * dt;
    const float diff   = target - m_gimbalAngleDeg;
    m_gimbalAngleDeg = (std::abs(diff) <= step)
        ? target                                                   // 本帧到位 → 精确落在目标
        : m_gimbalAngleDeg + (diff > 0.f ? step : -step);
    if (m_gimbalAngleDeg == m_gimbalBuiltDeg) return;
    m_gimbalBuiltDeg = m_gimbalAngleDeg;

    // 同一算式算一次 → 相邻甲片共享的端点逐位相同（重建多边形依赖此）
    const float rad = m_gimbalAngleDeg * Const::PI / 180.f;
    const float c = std::cos(rad), s = std::sin(rad);
    const size_t n = m_nozzleRelVerts.size();
    std::vector<sf::Vector2f> pts(n);
    for (size_t i = 0; i < n; ++i) {
        const sf::Vector2f& r = m_nozzleRelVerts[i];
        pts[i] = sf::Vector2f(m_nozzlePivotLocal.x + r.x * c - r.y * s,
                              m_nozzlePivotLocal.y + r.x * s + r.y * c);
    }
    armor.SetModulePlatePoints(m_hardware.nozzleModuleId, pts);   // 保长变形，见该函数契约
}
