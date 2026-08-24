#include "ShipEnemy.h"
#include "ShipPlayer.h"
#include "Bullet.h"
#include "Missile.h"
#include "../entities/Rocket.h"       // ApplyRocketThrust 共享推进例程
#include "../world/Nagv.h"
#include "../world/effects.h"
#include "../world/SimpleExhaustRenderer.h"
#include "../world/ShipRenderer.h"
#include <cmath>
#include <cstdlib>

namespace {

// ── EngineDef → 推进参数（敌舰不从 Rocket 继承，自行存参数并调共享推进例程）──
// 推进剂不再由引擎声明，改从储罐抽取；此处只取推力/排气速度。
Rocket::Config rocketConfigFromConfig(const ShipConfig& cfg) {
    Rocket::Config c;
    if (const EngineDef* e = ShipHardware::FindEngine(cfg)) {
        c.maxThrust_N         = e->maxThrust_N;
        c.exhaustVelocity_mps = e->exhaustVelocity_mps;
    }
    return c;
}

}  // namespace

// ============================================================
// 构造
// ============================================================

ShipEnemy::ShipEnemy(const ShipConfig& cfg, sf::Vector2f pos, sf::Vector2f vel)
    : Body(pos, vel, 1.f, 0.f, 0.f)   // 推进剂由储罐提供, Body 初始 fuel 0; dryMass 由质量模型覆盖
    , m_fireControl(1, cfg.combat)   // ownerType = 1 (enemy side)
{
    // ── 推进参数：从引擎模块读 Chemical 二参数（推力/排气速度）──
    const Rocket::Config rc = rocketConfigFromConfig(cfg);
    m_maxThrust_N         = rc.maxThrust_N;
    m_exhaustVelocity_mps = rc.exhaustVelocity_mps;

    // ── 装配硬件：装甲几何 + 子系统模块 + 能力 + 交战规则 ──
    ShipHardware::Build(m_hardware, armor, cfg, 1);

    // ── 流体系统：从 Tank 模块装配（与玩家一致），推进反应质量(H2O)从储罐抽取 ──
    for (const auto& ts : m_hardware.tankSlots) {
        int id = m_fluid.addTank(ts.def.fluid, ts.def.capacity_kg,
                                 ts.def.priority, ts.def.reserveFraction);
        m_fluid.bindTankModule(id, &armor, ts.moduleId);
    }
    fuelMass = m_fluid.getTotal(FluidType::Deut) + m_fluid.getTotal(FluidType::H2O);

    // ── 角运动：刚体力学（质心 + 转动惯量来自质量模型，"干质量"退役）──
    setAngularMode(AngularMode::Simulated);
    m_maxAngVel   = cfg.maxAngularVel_dps;
    m_maxAngAccel = cfg.angularAccel_dps2;
    m_mass.build(cfg);
    dryMass = m_mass.structuralMass;
    float m; sf::Vector2f com; float fullI;
    m_mass.evaluate(1.f, m, com, fullI);   // 满载质心/惯量（初始满燃料）
    setComLocal(com);
    setMomentOfInertia(fullI);
    // 动量轮扭矩：0 → 满载时恰好满足 maxAngAccel（I 大 → 实际 α 小 → 真变慢）
    m_wheelTorque = (cfg.reactionWheelTorque_Nm > 0.f)
        ? cfg.reactionWheelTorque_Nm
        : cfg.angularAccel_dps2 * (3.14159265f / 180.f) * fullI;

    // ── AI 导航参数 ──
    enemyNavParams.optimalDistance  = 750.f + rand() % 200;
    enemyNavParams.radialFactor     = 0.05f;
    enemyNavParams.tangentialFactor = 3.0f;
    enemyNavParams.orbitDirection   = (rand() % 2 == 0) ? 1.0f : -1.0f;
    enemyNavParams.linearDamping    = 0.005f;
}

// ============================================================
// executeCommand — 设状态（积分前）
// ============================================================
// 只设推进/旋转意图；开火（CIWS/拦截/主炮）在 updatePhysics 之后由
// fireWeapons 用积分后炮口位置执行，避免子弹出生点落后渲染的船体。

std::vector<TelemetrySnapshot::Feedback>
ShipEnemy::executeCommand(const ShipCommand& cmd, float dt) {
    std::vector<TelemetrySnapshot::Feedback> results;

    // ── 推进：主引擎沿船头指向喷射，推力方向 = 船体朝向；反应质量从储罐抽取 ──
    if (cmd.thrustRequest > 0.f) {
        // ★ 引擎模块被摧毁 → 停止推进
        bool engineAlive = !m_hardware.hasEngine
                         || !armor.IsModuleDestroyed(m_hardware.engineModuleId);
        if (engineAlive) {
            float rad = angle * 3.14159265f / 180.f;
            sf::Vector2f facingDir(std::cos(rad), std::sin(rad));
            applyThrustFromFluid(dt, cmd.thrustRequest, facingDir);
        }
    }

    // ── 旋转：bang-bang 控制器，每帧根据 (误差, 当前角速度) 决定加速/减速 ──
    if (cmd.aimDirection.x != 0.f || cmd.aimDirection.y != 0.f) {
        sf::Vector2f toTarget = cmd.aimDirection - position;
        float len2 = toTarget.x * toTarget.x + toTarget.y * toTarget.y;
        if (len2 > 0.0001f) {
            float desiredAngle = std::atan2(toTarget.y, toTarget.x) * 180.f / 3.14159265f;
            float error = desiredAngle - angle;
            while (error > 180.f)  error -= 360.f;
            while (error < -180.f) error += 360.f;

            // 以当前角速度刹车所需距离 (deg)
            float stopDist = (angularVelocity * angularVelocity) / (2.f * m_maxAngAccel);

            float alpha;
            if (std::abs(error) < 0.5f && std::abs(angularVelocity) < 1.f) {
                alpha = 0.f;  // 到达目标，停住
            } else if (error > 0.f) {
                // 目标在逆时针方向
                if (angularVelocity < -1.f) {
                    alpha =  m_maxAngAccel;   // 正往反方向转 → 刹车（逆时针加力）
                } else if (error <= stopDist) {
                    alpha = -m_maxAngAccel;   // 快到了 → 减速
                } else {
                    alpha =  m_maxAngAccel;   // 加速接近
                }
            } else {
                // 目标在顺时针方向
                if (angularVelocity > 1.f) {
                    alpha = -m_maxAngAccel;   // 正往反方向转 → 刹车
                } else if (-error <= stopDist) {
                    alpha =  m_maxAngAccel;   // 快到了 → 减速
                } else {
                    alpha = -m_maxAngAccel;   // 加速接近
                }
            }

            float I = getMomentOfInertia();
            // 魔法动量轮：请求扭矩 = α·I，轮子固定扭矩上限截断（I 大 → 实际 α 小 → 真变慢）
            float torque = alpha * I;
            if (torque >  m_wheelTorque) torque =  m_wheelTorque;
            if (torque < -m_wheelTorque) torque = -m_wheelTorque;
            applyTorque(torque);
        }
    }

    return results;
}

// ============================================================
// fireWeapons — 开火（物理积分后）
// ============================================================
// 用积分后的 position/angle 计算炮口：CIWS/动能拦截、发射管、主炮。

std::vector<TelemetrySnapshot::Feedback>
ShipEnemy::fireWeapons(const ShipCommand& cmd, float dt,
                       std::vector<Bullet>& bullets,
                       std::list<Missile>& missiles,
                       int& bulletId) {
    std::vector<TelemetrySnapshot::Feedback> results;

    // ── CIWS + 动能拦截（目标由 FireControl 分配 → 拦截队列，发射管自取）──
    {
        auto orders = m_fireControl.evaluate(dt, missiles, position, velocity,
                                             m_hardware);
        float shipAng = angle * 3.14159265f / 180.f;   // 船头世界角 → CIWS 炮塔跟踪
        for (auto& ciws : m_hardware.ciws) {
            if (!ciws.isAlive()) continue;   // 炮台模块被摧毁 → 跳过
            ciws.update(dt, hullOrigin(), velocity, shipAng, orders.ciwsTarget, bullets, bulletId);
        }
    }

    // ── 发射管自取双队列（拦截优先；所有管互为备份）──
    m_hardware.updateLaunchers(dt, hullOrigin(), velocity, missiles);

    // ── 主炮 ──
    if (cmd.fireGun.active) {
        auto fb = executeGun(cmd.fireGun, dt, bullets, bulletId);
        results.push_back(fb);
    }

    // ── 导弹 (测试期间禁用) ──
    //     重新启用时：请求入 m_hardware.asmQueue，由存活发射管自取（与玩家同路径）
    // if (cmd.launchMissile.active) {
    //     ... enqueue ASM request ...
    // }

    return results;
}

TelemetrySnapshot::Feedback ShipEnemy::executeGun(const ShipCommand::FireGun& fg, float dt,
                                                    std::vector<Bullet>& bullets, int& bulletId) {
    bool fired = false;
    if (fg.active) {
        const float rad = angle * 3.14159265f / 180.f;   // 船头世界角
        for (auto& g : m_hardware.guns) {
            // 瞄准方向从炮台挂架原点指向目标（而非舰船中心）。
            // 未绑定模块 → mountPoint 回退 ship 中心, 行为不变。
            sf::Vector2f origin = g.mountPoint(hullOrigin());
            sf::Vector2f aimDir = fg.aimPoint - origin;
            float len = std::sqrt(aimDir.x * aimDir.x + aimDir.y * aimDir.y);
            if (len > 0.001f) {
                float targetAng = std::atan2(aimDir.y, aimDir.x);
                // 敌人无常开通道: 开火期间就地步进炮管, ±15° 内开火
                if (g.trackTurret(dt, rad, targetAng)) {
                    // 开火方向 = 炮口实际世界指向 (与炮管视觉一致)
                    aimDir = g.barrelWorldDir(rad);
                    // Gun::tryFire 内部检查 isAlive()（含模块摧毁）
                    if (g.tryFire(dt, hullOrigin(), velocity, aimDir, bullets, bulletId))
                        fired = true;
                }
            }
        }
    }
    return fired ? TelemetrySnapshot::Feedback{"GUN", "FIRED"}
                 : TelemetrySnapshot::Feedback{"GUN", ""};
}

// ============================================================
// 物理更新
// ============================================================

void ShipEnemy::updatePhysics(float dt) {
    // 燃料消耗 → 实时移动质心 / 降低转动惯量（"干质量"退役，质量来自质量模型）
    fuelMass = m_fluid.getTotal(FluidType::Deut) + m_fluid.getTotal(FluidType::H2O);
    {
        float cap = m_fluid.getCapacity(FluidType::Deut) + m_fluid.getCapacity(FluidType::H2O);
        float frac = (cap > 0.f) ? fuelMass / cap : 0.f;
        float cm; sf::Vector2f ccom; float cI;
        m_mass.evaluate(frac, cm, ccom, cI);
        setComLocal(ccom);
        setMomentOfInertia(cI);
    }

    Body::update(dt);
    if (angularVelocity >  m_maxAngVel) angularVelocity =  m_maxAngVel;
    if (angularVelocity < -m_maxAngVel) angularVelocity = -m_maxAngVel;
    armor.SetPosition(hullOrigin());
    armor.SetVelocity(velocity);
    armor.SetRotation(angle+90.f);
}

// ============================================================
// 化学推进（从储罐抽 H2O 反应质量）
// ============================================================
// 质量流率 mdot = 油门 × maxThrust / Ve（火箭方程 F = mdot·Ve）。
// 实际能抽到多少抽多少（储罐耗尽 → 抽 0 → 无推力），推力按实际流率反推。
void ShipEnemy::applyThrustFromFluid(float dt, float throttle, sf::Vector2f dir) {
    float len2 = dir.x * dir.x + dir.y * dir.y;
    if (len2 < 1e-12f || m_maxThrust_N <= 0.f || m_exhaustVelocity_mps <= 0.f)
        return;
    sf::Vector2f d = (std::abs(len2 - 1.f) < 1e-6f) ? dir : dir / std::sqrt(len2);

    // 目标质量流率 → 本帧需求
    float mdot  = throttle * m_maxThrust_N / m_exhaustVelocity_mps;
    float drawn = m_fluid.draw(FluidType::H2O, mdot * dt);   // 实际抽到的反应质量
    if (drawn <= 0.f) return;

    // 按实际流率反推推力并施加；在喷管尾缘施力（力臂 → 力矩），无 Nozzle 模块 → 回退船中心
    float thrustN = (drawn / dt) * m_exhaustVelocity_mps;
    sf::Vector2f nozzle = (m_hardware.nozzleModuleId >= 0)
        ? armor.LocalToWorld(m_hardware.nozzleTailLocal) : hullOrigin();
    applyForceAt(d * thrustN, nozzle);

    fuelMass = m_fluid.getTotal(FluidType::Deut) + m_fluid.getTotal(FluidType::H2O);
}

// ============================================================
// snapshot
// ============================================================

TelemetrySnapshot ShipEnemy::snapshot() const {
    TelemetrySnapshot snap;

    // 推进剂 = 储罐 H2O（反应质量）
    snap.propellant_kg    = m_fluid.getTotal(FluidType::H2O);
    snap.maxPropellant_kg = m_fluid.getCapacity(FluidType::H2O);

    snap.position = position;
    snap.velocity = velocity;
    snap.speed_mps = std::sqrt(velocity.x * velocity.x + velocity.y * velocity.y);

    int totalMissiles = 0;
    for (const auto& slot : m_hardware.magazines) totalMissiles += slot.mag.totalCount();
    snap.missileCount = totalMissiles;

    return snap;
}

// ============================================================
// 渲染
// ============================================================

void ShipEnemy::draw(sf::RenderWindow& window) {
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

// ============================================================
// 死亡判定
// ============================================================

bool ShipEnemy::isDead() const {
    bool anyAttackAlive = false;
    bool hasAttackModule = false;
    for (int i = 0; i < armor.GetModuleCount(); ++i) {
        if (armor.IsModuleDestroyed(i)) continue;
        const auto* def = armor.GetModuleDef(i);
        if (def && def->type == ModuleType::Attack) {
            hasAttackModule = true;
            anyAttackAlive = true;
            break;
        }
    }
    // ★ 无攻击模块的纯结构/靶船不判死（碰撞测试靶需存活）；仅当有攻击模块且全部被毁才死
    return hasAttackModule && !anyAttackAlive;
}

float ShipEnemy::getBulletSpeed() const {
    const Gun* gun = m_hardware.primaryGun();
    return gun ? gun->getBulletSpeed() : 1000.f;
}
