#include "ShipEnemy.h"
#include "Bullet.h"
#include "Missile.h"
#include "../entities/Rocket.h"       // ApplyRocketThrust 共享推进例程 / Rocket::Config
#include "../world/Nagv.h"
#include "../world/effects.h"
#include "../world/SimpleExhaustRenderer.h"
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
    : ShipEntity(cfg, pos, vel, /*ownerType=*/1)
{
    // ── 推进参数：从引擎模块读 Chemical 二参数（推力/排气速度）──
    const Rocket::Config rc = rocketConfigFromConfig(cfg);
    m_maxThrust_N         = rc.maxThrust_N;
    m_exhaustVelocity_mps = rc.exhaustVelocity_mps;

    // ── 装配硬件：装甲几何 + 子系统模块 + 能力 + 交战规则 ──
    buildHardware(cfg, 1);

    // ── 流体系统：从 Tank 模块装配，推进反应质量(H2O)从储罐抽取 ──
    assembleFluidTanks();

    // ── 角运动：刚体力学（质心 + 转动惯量来自质量模型）──
    initMassModel(cfg, /*wheelDefaultNm=*/5e6f);

    // ── AI 导航参数 ──
    enemyNavParams.optimalDistance  = 750.f + rand() % 200;
    enemyNavParams.radialFactor     = 0.05f;
    enemyNavParams.tangentialFactor = 3.0f;
    enemyNavParams.orbitDirection   = (rand() % 2 == 0) ? 1.0f : -1.0f;
    enemyNavParams.linearDamping    = 0.005f;

    // ★ 一出生即死(零攻击模块→纯靶)的船从不被积分 → integrateFrame 不执行 →
    //   否则 armor 位姿永不初始化, 船体被画在世界原点、与 Body::position 错位。
    //   此处主动同步一次, 让渲染位姿 = 真实身体位姿(活船下一帧 integrateFrame 会照常覆盖)。
    syncVisuals();
}

// ============================================================
// executeCommand — 设状态（积分前）
// ============================================================
// 只设推进/旋转意图；开火（CIWS/拦截/主炮）在 updatePhysics 之后由
// fireWeapons 用积分后炮口位置执行，避免子弹出生点落后渲染的船体。

std::vector<TelemetrySnapshot::Feedback>
ShipEnemy::executeCommand(const ShipCommand& cmd, float dt) {
    // 敌舰无反馈子系统 → 恒空返回（Feedback 通道玩家专属；此处仅满足统一纯虚签名）
    // ── 推进：主引擎沿船头指向喷射，推力方向 = 船体朝向；反应质量从储罐抽取 ──
    if (cmd.thrustRequest > 0.f) {   // 开关 (thrustRequest=0/1)；节流量在 throttleTarget
        // ★ 引擎模块被摧毁 → 停止推进
        bool engineAlive = !m_hardware.hasEngine
                         || !armor.IsModuleDestroyed(m_hardware.engineModuleId);
        if (engineAlive) {
            float rad = angle * 3.14159265f / 180.f;
            sf::Vector2f facingDir(std::cos(rad), std::sin(rad));
            applyThrustFromFluid(dt, cmd.throttleTarget, facingDir);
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
            // 动量轮 = 固定扭矩源 (N·m)：所需扭矩 τ = α_rad·I = α_deg·(π/180)·I，
            // 与轮上限同单位(N·m) clamp；再转回 applyTorque 期望的 deg/s²·kg·m²。
            float torqueNm = alpha * (3.14159265f / 180.f) * I;
            if (torqueNm >  m_wheelTorque) torqueNm =  m_wheelTorque;
            if (torqueNm < -m_wheelTorque) torqueNm = -m_wheelTorque;
            applyTorque(torqueNm * (180.f / 3.14159265f));
        }
    }

    return {};
}

// ============================================================
// 物理更新（共享尾段在 ShipEntity::integrateFrame）
// ============================================================

void ShipEnemy::updatePhysics(float dt) {
    integrateFrame(dt);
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
    // fuelMass 无需在此手写求和 —— 本帧稍后 integrateFrame→recomputeMassFromFuel
    // 已按储罐总量重算并推质心/惯量（求和的唯一实现）。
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
// 死亡判定
// ============================================================

bool ShipEnemy::isDead() const {
    // 战斗死亡 = 已无任何可作战的攻击模块 → 由 cleanupDeadEntities 转残骸。
    // （曾留"无攻击模块的纯靶船永不判死"兜底；残骸机制已取代它，不再需要让靶船永生。）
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
