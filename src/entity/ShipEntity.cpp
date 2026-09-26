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

// ── 装配器：装甲几何 + 子系统模块 + 能力 + 交战规则（ownerType 决定装甲形态/侧向）──
void ShipEntity::buildHardware(const ShipConfig& cfg, int ownerType) {
    ShipHardware::Build(m_hardware, armor, cfg, ownerType);
    initNozzleGimbal();   // 几何已就绪 → 采集喷管甲片顶点（相对枢轴）
}

// ── 流体系统：从 Tank 模块装配（推进反应质量 H2O 从储罐抽取）──
// fuelMass 不在此赋初值 —— 由构造后期 initMassModel → recomputeMassFromFuel 统一推导。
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
    // 装甲枢轴是船体原点，核弹的距离衰减要用质心 → 把质量模型算出的质心偏移一并喂进去。
    // （comLocal 与 armor 同系：Body.h 注明"在装甲本地系，船头=-y"，本帧必需同步）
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

// ============================================================
// fireWeapons — 开火（物理阶段）[两舰统一共享]
// ============================================================
// 用本帧渲染用的同一份 position/angle 计算炮口 —— 位姿在 tick 末才推进，故出生点自带与画面上的船体对齐。
// 帧序无阵营分支：
//   炮管常开预转 → 主炮(门控=cfg 容差) → 火控触发 → 评估 →
//   CIWS(ENGAGED 反馈) → 导弹入列(无备弹自动丢弃批次, 防 pending 泄漏) → 发射管自取。
// 仅差异: 开火音(真空不传声, ownerType 0 玩家才播)与门控容差(m_fireAlignDeg 由 cfg 注入)。
// 敌舰导弹共用同路径——"无可用备弹"时 pickSlot 返回 -1 → 走丢弃分支, 不用注释掉发射代码。

std::vector<TelemetrySnapshot::Feedback>
ShipEntity::fireWeapons(const ShipCommand& cmd, float dt,
                        std::vector<Bullet>& bullets,
                        std::list<Missile>& missiles,
                        int& bulletId) {
    std::vector<TelemetrySnapshot::Feedback> results;

    const float shipAng = angle * Const::PI / 180.f;   // 船头世界角 (与 armor 约定一致)
    const float tolRad  = m_fireAlignDeg * (Const::PI / 180.f);

    // ── 0. 弹种切换（意图 → 状态）：全舰主炮统一切到下一个有弹的槽 ──
    // 与火控开关无关：可以在待机时先把弹种选好。
    if (cmd.gun.cycleAmmo) {
        for (auto& g : m_hardware.guns) g.selectNextSlot();
    }
    // 导弹选型同理：在对舰任务候选序上前进到下一个有弹的弹种（弹尽自动顺延）。
    if (cmd.missile.cycleAmmo) m_hardware.cycleAsmAmmo();

    // ── 1+2. 主炮瞄准/开火：火控开关关 → 待机(不 track, 炮保持相对静止) ──
    // 逐门炮各自解指向 → 多主炮(挂架偏移/弹速不同)提前量各自正确，无"只对中心那门对"偏差。
    //   mode0 = 直指 aimPos(鼠标/直射, 无提前量)
    //   mode1 = 追踪目标: 以本炮口 + 本炮弹速现调 Nagv 算提前量 (无正解 → (0,0) → 本帧不动炮)
    bool mainFired = false;
    if (cmd.gun.fireControl) {
        for (auto& g : m_hardware.guns) {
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
            // 反馈与实际击发对齐：无炮对准/无弹 → 不谎报 FIRED
            if (mainFired)
                results.push_back({"GUN", "FIRED"});
        }
    }
    // 开火音: 真空不传声 → 仅玩家(ownerType 0)可闻
    if (mainFired && m_ownerType == 0) {
        SoundEffectPlayer::getInstance().play("shoot", 20.f, 4.f);
    }

    // ── 3. 火控触发（读取 ShipCommand 的发射意图 → FireControl）──
    if (cmd.launchASM.active)  m_fireControl.triggerASM(cmd.launchASM.count);
    if (cmd.launchNuke.active) m_fireControl.triggerNuke();

    // ── 4. 火控评估：每帧一次，拦截批次直接入 hw.interceptorQueue ──
    // FireControl 不持有配置：拦截请求只带任务主张 + 选中弹种 id。
    auto fcOrders = m_fireControl.evaluate(dt, missiles, position, velocity, m_hardware);

    // ── 5. CIWS（目标由 FireControl 分配, 所有存活炮台共享同一目标）──
    {
        bool anyEngaged = false;
        for (auto& ciws : m_hardware.ciws) {
            if (!ciws.isAlive()) continue;
            ciws.update(dt, hullOrigin(), velocity, shipAng,
                        fcOrders.ciwsTarget, bullets, bulletId);
            anyEngaged = true;
        }
        if (anyEngaged && fcOrders.ciwsTarget)
            results.push_back({"CIWS", "ENGAGED"});
    }

    // ── 6. 导弹发射（ASM 齐射 / 驾束核弹 → 共享 asmQueue；发射管自取，互为备份）──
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
                // 本舰无可用对舰备弹 → 丢弃批次（防 pending 泄漏）——敌舰 ammo=0 也走此丢弃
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

    // ── 7. 发射管自取双队列（拦截优先；本帧评估入队的批次立即可发）──
    m_hardware.updateLaunchers(dt, hullOrigin(), velocity, missiles);

    return results;
}

// ============================================================
// 渲染：炮管 (纯视觉, 无碰撞) + 船体（两舰逐字共享）
// ============================================================

void ShipEntity::draw(sf::RenderWindow& window) {
    if (ShipRenderer::isWireframe()) { armor.Draw(window); return; }

    // ── 炮管: 主炮 + CIWS ──
    // 组装逻辑与主菜单预览逐字共享 (ShipHardware::collectBarrels)。
    // shipWorldAngle 传 angle(度)：与 syncVisuals 的 armor 旋转 (angle+90) 同约定。
    std::vector<BarrelRenderInfo> barrels;
    m_hardware.collectBarrels(barrels, hullOrigin(), angle);

    ShipRenderer::draw(window, armor, {}, {}, barrels, isWreck());
}

// ============================================================
// 共享查询
// ============================================================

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

// 尾焰/施力点锚点: 无喷管模块 → 船体原点 + 船尾向（与 angle 约定一致：船头朝 +x）
void ShipEntity::exhaustAnchor(sf::Vector2f& outPos, sf::Vector2f& outDir) const {
    if (computeNozzleAnchor(outPos, outDir)) return;
    const float rad = angle * Const::PI / 180.f;
    outPos = hullOrigin();
    outDir = sf::Vector2f(-std::cos(rad), -std::sin(rad));
}

// ============================================================
// 姿控力矩（★ RCS 取代动量轮）
// ============================================================
namespace {

// 力臂下限 (m)：低于它视为"力线穿过质心" —— 力矩 ≈ 0，但照样烧工质、还添净力，故不点火。
constexpr float kRcsArmMin_m = 1.f;

// RCS 死区 (deg/s)：本帧要求的【角速度修正量】α·dt 低于它就不点火。
//   近零时若还强行满喷，会一直来回点（废工质 + 看着抖）；留一点残余角速度无所谓。
constexpr float kRcsAngVelDeadband_dps = 0.1f;

// RCS 尾焰起点半宽 = 模块半宽 × 1/2（RCS 焰本来就小，不做任何目视放大）。
//   主发喷管不同 —— 整个出口就是喷流起点，故那边直接取模块半宽。
constexpr float kRcsPlumeNearFrac = 0.5f;

// 喷口力矩系数：本口满推力产生的绕 z 力矩 = coeff × F。
//   τ = cross(r, F)，F = −dir·F ⇒ coeff = −cross(r, dir)；coeff > 0 ⇒ 产生 +τ（角度增大方向）。
//   dir 是【喷流(排气)方向】（与 nozzleTailAxis 同口径），所以那个负号不能丢。
float rcsArmCoeff(const ShipHardware::RcsNozzle& n, sf::Vector2f com) {
    const sf::Vector2f r = n.localPos - com;
    return -(r.x * n.localDir.y - r.y * n.localDir.x);
}

}  // namespace

float ShipEntity::attitudeTorqueMax(float sign) const {
    if (!m_hardware.hasRcs) return m_wheelTorque;   // 未装 RCS → 旧固定扭矩源
    float sum = 0.f;
    for (const auto& n : m_hardware.rcsNozzles) {
        if (n.moduleId < 0 || armor.IsModuleDestroyed(n.moduleId)) continue;
        const float c = rcsArmCoeff(n, getComLocal());
        if (c * sign > 0.f && std::abs(c) >= kRcsArmMin_m) sum += c * sign * n.thrust_N;
    }
    return sum;
}

void ShipEntity::applyAttitudeTorque(float alphaDeg, float dt) {
    const float tauReq = alphaDeg * (Const::PI / 180.f) * getMomentOfInertia();

    if (!m_hardware.hasRcs) {
        // 未装 RCS：固定扭矩源 + 上限 clamp（旧行为，逐位不变）
        applyTorque(std::clamp(tauReq, -m_wheelTorque, m_wheelTorque));
        return;
    }
    if (tauReq == 0.f || dt <= 0.f) return;
    // 死区：修正量太小 → 不修正。★ 按【修正量 α·dt】判而非 |ω|，否则从静止起步会被挡掉。
    if (std::abs(alphaDeg) * dt < kRcsAngVelDeadband_dps) return;

    const float sign   = (tauReq > 0.f) ? 1.f : -1.f;
    const float tauMax = attitudeTorqueMax(sign);
    if (tauMax <= 0.f) return;                                  // 该方向无可用喷口（全毁/力臂不达标）
    const float k = std::min(1.f, std::abs(tauReq) / tauMax);   // 连续节流：远离目标 → 1

    for (const auto& n : m_hardware.rcsNozzles) {
        if (n.moduleId < 0 || armor.IsModuleDestroyed(n.moduleId)) continue;
        if (n.thrust_N <= 0.f || n.ve_mps <= 0.f) continue;
        const float c = rcsArmCoeff(n, getComLocal());
        if (c * sign <= 0.f) continue;                          // 这口产生的力矩方向不对
        if (std::abs(c) < kRcsArmMin_m) continue;               // 力臂太短

        // 抽多少算多少（与主发 applyThrustFromFluid 同构）：耗尽 → 平滑衰减，不是二元开关
        const float drawn = m_fluid.draw(n.fluid, n.thrust_N * k / n.ve_mps * dt);
        if (drawn <= 0.f) continue;
        const float thrust = (drawn / dt) * n.ve_mps;

        // 施力：锚点/方向 装甲本地 → 世界；喷流方向取反 = 推力方向
        const sf::Vector2f posW = armor.LocalToWorld(n.localPos);
        sf::Vector2f dirW = armor.LocalToWorld(n.localPos + n.localDir) - posW;
        const float len = std::hypot(dirW.x, dirW.y);
        if (len < 1e-4f) continue;
        dirW /= len;
        applyForceAt(-dirW * thrust, posW);

        // 尾焰：与主发同一条形状规格（梯形 + 批量模糊 + 加性合成）
        //   起点半宽 = 模块半宽 × 1/2（见上面的常量）
        if (m_exhaustFx && n.exitHalfWidth > 0.f)
            m_exhaustFx->submit(MakeTrapezoidPlume(
                posW, dirW, n.exitHalfWidth * kRcsPlumeNearFrac));
    }
}

// ============================================================
// 主发矢量（喷管绕顶边中点摆动；真几何 = 就地重建甲片）
// ============================================================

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
