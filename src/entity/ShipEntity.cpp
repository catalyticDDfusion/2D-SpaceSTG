#include "ShipEntity.h"
#include "core/Constants.h"   // Const::PI
#include "../world/ShipRenderer.h"
#include "../world/music.h"    // SoundEffectPlayer (开火音, 仅玩家播)
#include "../world/Nagv.h"     // predictiveInterceptVector (mode1 逐炮现算提前量)
#include <cmath>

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
}

// ── 流体系统：从 Tank 模块装配（推进反应质量 H2O 从储罐抽取）──
// fuelMass 不再在此赋初值 —— 由构造后期 initMassModel → recomputeMassFromFuel
// 统一按储罐总量种下，求和只留在 recomputeMassFromFuel 一处。
void ShipEntity::assembleFluidTanks() {
    for (const auto& ts : m_hardware.tankSlots) {
        int id = m_fluid.addTank(ts.def.fluid, ts.def.capacity_kg,
                                 ts.def.priority, ts.def.reserveFraction);
        m_fluid.bindTankModule(id, &armor, ts.moduleId);
    }
}

// ── 刚体质量模型（质心 + 转动惯量唯一来源；"干质量"退役）──
// 动量轮 = 固定扭矩源(N·m)。角加速度由 α = τ/I 决定（I 随燃料变 → 船越轻转越快）。
void ShipEntity::initMassModel(const ShipConfig& cfg, float wheelDefaultNm) {
    setAngularMode(AngularMode::Simulated);
    m_maxAngVel   = cfg.maxAngularVel_dps;
    m_maxAngAccel = cfg.angularAccel_dps2;
    m_mass.build(cfg);
    dryMass = m_mass.structuralMass;
    // 初始满燃料 → recomputeMassFromFuel 按储罐总量种下 fuelMass 并推满载质心/惯量
    // （燃料求和的唯一实现；不在此处重复 evaluate）
    recomputeMassFromFuel();
    // 配置显式给出 reactionWheelTorque_Nm 则以其为准，否则用阵营默认（玩家 1e8 / 敌 5e6）
    m_wheelTorque = (cfg.reactionWheelTorque_Nm > 0.f)
        ? cfg.reactionWheelTorque_Nm
        : wheelDefaultNm;
}

// ============================================================
// 运动学推进（两舰逐字共享，每 tick 末统一调用）
// ============================================================
// 1) 燃料消耗 → 实时移动质心 / 降低转动惯量
// 2) 运动学积分 (Body::commitStep)
// 3) 装甲世界态同步
// 子类 prepareStep 在物理阶段把【引擎推力喂给】与【尾焰几何喂出】做完 ——
// 两者读的都是推进前的状态（= 本帧渲染用的那一份），故不必关心调用序。

void ShipEntity::recomputeMassFromFuel() {
    fuelMass = m_fluid.getTotal(FluidType::Deut) + m_fluid.getTotal(FluidType::H2O);
    {
        float cap = m_fluid.getCapacity(FluidType::Deut) + m_fluid.getCapacity(FluidType::H2O);
        float frac = (cap > 0.f) ? fuelMass / cap : 0.f;
        float cm; sf::Vector2f ccom; float cI;
        m_mass.evaluate(frac, cm, ccom, cI);
        setComLocal(ccom);
        setMomentOfInertia(cI);
    }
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
// 敌舰导弹共用同路径——"备弹 0"时 findSlotByRole 拿空弹 → 走丢弃分支, 不用注释掉发射代码。

std::vector<TelemetrySnapshot::Feedback>
ShipEntity::fireWeapons(const ShipCommand& cmd, float dt,
                        std::vector<Bullet>& bullets,
                        std::list<Missile>& missiles,
                        int& bulletId) {
    std::vector<TelemetrySnapshot::Feedback> results;

    const float shipAng = angle * Const::PI / 180.f;   // 船头世界角 (与 armor 约定一致)
    const float tolRad  = m_fireAlignDeg * (Const::PI / 180.f);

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
                if (g.tryFire(dt, hullOrigin(), velocity, fireDir, bullets, bulletId))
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
    // 拦截弹调参随 cmd 传入（FireControl 不持有配置，只按 cmd 快照成拦截请求）
    auto fcOrders = m_fireControl.evaluate(dt, missiles, position, velocity,
                                           m_hardware, cmd.interceptorTuning);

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
            const int slotIdx = m_hardware.findSlotByRole(true, 1, &mag);   // 反舰 → 优先核战斗部槽
            const MissileAmmoType* ammo = mag ? mag->getSlotAmmo(slotIdx) : nullptr;
            if (ammo) {
                // ★ 调参来自 cmd（下单时快照，挂载后冻结）；动能 ASM 会在弹内自行忽略引信/近炸
                for (int i = 0; i < fcOrders.asmCount; ++i) {
                    LaunchCommand lc;
                    lc.target          = fcOrders.asmTarget;
                    lc.missileId       = ammo->id;
                    lc.navGain         = cmd.asmTuning.navGain;
                    lc.fuze            = cmd.asmTuning.fuze;
                    lc.proxDist        = cmd.asmTuning.proxDist;
                    lc.contactStandoff = kMissileContactStandoff;
                    m_hardware.asmQueue.push_back(lc);
                }
                m_fireControl.reportASMLaunched(fcOrders.asmCount);
                totalQueued += fcOrders.asmCount;
            } else {
                // 本舰无反舰备弹 → 丢弃批次（防 pending 泄漏）——敌舰 ammo=0 也走此丢弃
                m_fireControl.reportASMLaunched(fcOrders.asmCount);
            }
        }

        // 驾束核弹 — 入 asmQueue（beam-riding 弹架）
        // ★ 本弹不参与调参：无实体目标 → 不制导（navGain 无读取点）、不能近炸（proxDist 无读取点）、
        //   不进碰撞判定（contactStandoff 无读取点）；引爆走空格（PlayingState::detonateBeamNukes）。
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

// 喷管尾缘世界锚点: 原点 = 尾缘中心, 外法向 = 尾缘轴向 (装甲局部 → 世界)
bool ShipEntity::computeNozzleAnchor(sf::Vector2f& outPos, sf::Vector2f& outDir) const {
    if (m_hardware.nozzleModuleId < 0) return false;
    const sf::Vector2f& tl = m_hardware.nozzleTailLocal;
    const sf::Vector2f& ta = m_hardware.nozzleTailAxis;
    outPos = armor.LocalToWorld(tl);
    outDir = armor.LocalToWorld(tl + ta) - armor.LocalToWorld(tl);  // 平移抵消 → 纯旋转
    float len = std::hypot(outDir.x, outDir.y);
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

// 动量轮 = 固定扭矩源 (N·m)：所需扭矩 τ = α_rad·I = α_deg·(π/180)·I，
// 与轮上限同单位(N·m) clamp；再转回 applyTorque 期望的 deg/s²·kg·m²。
void ShipEntity::applyReactionWheelTorque(float alphaDeg) {
    const float I = getMomentOfInertia();
    float torqueNm = alphaDeg * (Const::PI / 180.f) * I;
    if (torqueNm >  m_wheelTorque) torqueNm =  m_wheelTorque;
    if (torqueNm < -m_wheelTorque) torqueNm = -m_wheelTorque;
    applyTorque(torqueNm * (180.f / Const::PI));
}
