#include "ShipEnemy.h"
#include "core/Constants.h"   // Const::PI
#include "Bullet.h"
#include "Missile.h"
#include "../entities/Rocket.h"       // Rocket::Config（舰船参数换算用）
#include "../world/Nagv.h"
#include "../world/effects.h"
#include "../world/SimpleExhaustRenderer.h"
#include <algorithm>   // std::clamp (喷管反解)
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
    // ★ 装了 RCS 的敌舰动量轮归零（姿控交给喷口）；没装的保留轮子，否则无推力时转不动。
    initMassModel(cfg, m_hardware.hasRcs ? 0.f : 5e6f);

    // ★ 装甲世界位姿由构造期直接推导（不依赖“推进过一次”）——出生帧就会被渲染，
    //   而渲染读的就是这个位姿。活船下一次 updateKinematics 会照常覆盖它。
    syncVisuals();
}

// ============================================================
// executeCommand — 设状态（物理阶段）
// ============================================================
// 只设推进/旋转意图；开火（CIWS/拦截/主炮）在 prepareStep 之后由 fireWeapons 执行。
// 炮口与施力点都取“当时”的状态 —— 它与本帧渲染的船体是同一份（位姿在帧末才推进），
// 故“子弹出生点落后渲染船体”在结构上不可能发生。

std::vector<TelemetrySnapshot::Feedback>
ShipEnemy::executeCommand(const ShipCommand& cmd, float dt) {
    // 敌舰无反馈子系统 → 恒空返回（Feedback 通道玩家专属；此处仅满足统一纯虚签名）

    // ── 尾焰状态：本帧先清，推进分支里据实置位（物理阶段末由 submitExhaust 提交）──
    m_thrustActive = false;

    // ── 推进：反应质量从储罐抽取，沿喷管轴喷射（含矢量偏转；无喷管 → 回退船头向）──
    float thrustN = 0.f;   // 本帧实际推力 (N)：旋转分支的喷管反解要用
    if (cmd.thrustRequest > 0.f) {   // 开关 (thrustRequest=0/1)；节流量在 throttleTarget
        // ★ 引擎模块被摧毁 → 停止推进
        bool engineAlive = !m_hardware.hasEngine
                         || !armor.IsModuleDestroyed(m_hardware.engineModuleId);
        if (engineAlive) thrustN = applyThrustFromFluid(dt, cmd.throttleTarget);
    }

    // ── 旋转：bang-bang 控制器，每帧根据 (误差, 当前角速度) 决定加速/减速 ──
    if (cmd.aimDirection.x != 0.f || cmd.aimDirection.y != 0.f) {
        sf::Vector2f toTarget = cmd.aimDirection - position;
        float len2 = toTarget.x * toTarget.x + toTarget.y * toTarget.y;
        if (len2 > 0.0001f) {
            // 喷管几何（τ = −T·L·sinθ）：L = 枢轴到质心纵向距离 ⇒ 满偏力矩 tauGMax
            const float I        = getMomentOfInertia();
            const float L        = std::abs(m_hardware.nozzlePivotLocal.y - getComLocal().y);
            const float limitRad = m_hardware.engine.gimbalLimit_deg * Const::PI / 180.f;
            const bool  hasVec   = thrustN > 0.f && m_hardware.nozzleModuleId >= 0
                                && L > 1e-4f && limitRad > 1e-4f;
            const float tauGMax  = hasVec ? thrustN * L * std::sin(limitRad) : 0.f;

            // 刹车距离 (deg)：换向段数值积分（力矩 ∝ −sinθ：先帮倒忙 → 过零 → 才真刹车），
            //   摆到位后力矩恒定 ⇒ ω²/(2α) 解析收尾。无地平线截断（截断会误判成"刹不住"）。
            //   ★ 姿控侧（RCS/轮）按【刹车方向】取可用上限：RCS 可摧毁 ⇒ 两方向权限可能不等。
            auto brakeDistDeg = [&](float w) -> float {
                if (std::abs(w) < 1e-3f) return 0.f;
                const float brk   = (w > 0.f) ? -1.f : 1.f;   // 刹车所需力矩符号
                const float tauA  = attitudeTorqueMax(brk);
                // ★ 与下面 alphaCap 同口径：真正发得出去的 α 受 m_maxAngAccel 封顶
                const float aFull = std::min(m_maxAngAccel,
                    (tauGMax + tauA) / I * (180.f / Const::PI));
                if (!hasVec) return (w * w) / (2.f * aFull);  // 纯轮：恒 α，直接解析
                // 要 brk 方向的力矩 ⇒ 喷管目标角 = −brk·limit
                const float thetaT = -brk * m_hardware.engine.gimbalLimit_deg;
                const float rate   = m_hardware.engine.gimbalRate_dps;
                constexpr float h  = 1.f / 60.f;              // 换向积分步长 (s)
                const int steps    = (rate > 1e-4f)
                    ? (int)std::ceil(std::abs(thetaT - m_gimbalAngleDeg) / (rate * h)) : 0;
                float theta = m_gimbalAngleDeg, wp = w, dist = 0.f;
                for (int i = 0; i < steps; ++i) {
                    const float step = rate * h;
                    const float d    = thetaT - theta;
                    theta += (std::abs(d) <= step) ? d : (d > 0.f ? step : -step);
                    // ★ τ_g = −T·L·sinθ（同 updateNozzleGimbal 的 −turnRequest·limit），再按 aFull 封顶
                    const float aInst =
                        (-thrustN * L * std::sin(theta * Const::PI / 180.f) + brk * tauA)
                        / I * (180.f / Const::PI);
                    wp   += std::clamp(aInst, -aFull, aFull) * h;
                    dist += wp * h;
                    if (wp * w <= 0.f) return std::abs(dist);  // 换向途中 ω 已过零 → 停住
                }
                return std::abs(dist) + (wp * wp) / (2.f * aFull);   // 到位后恒 α 收尾
            };

            float desiredAngle = std::atan2(toTarget.y, toTarget.x) * 180.f / Const::PI;
            float error = desiredAngle - angle;
            while (error > 180.f)  error -= 360.f;
            while (error < -180.f) error += 360.f;

            // 本帧真能拿到的 α 上限 = (喷管满偏 + 该方向姿控)/I；配置里只是名义值（实际受 τ/I 限制）
            const float sgn = (error > 0.f) ? 1.f : -1.f;
            const float alphaCap = std::max(1e-6f, std::min(m_maxAngAccel,
                (tauGMax + attitudeTorqueMax(sgn)) / I * (180.f / Const::PI)));

            const float stopDist = brakeDistDeg(angularVelocity);

            // 到达死区 → 停；否则：正往反方向转 / 尚未到刹车点 → 顺目标方向加力，到了 → 反号减速
            //   ★ 死区宽度 = kRotValveDeadband_dps（与玩家同口径的姿控"阀门"）
            float alpha = 0.f;
            if (!(std::abs(error) < 0.5f && std::abs(angularVelocity) < kRotValveDeadband_dps)) {
                const bool push = (sgn * angularVelocity < -1.f)
                                || (std::abs(error) > stopDist);
                alpha = (push ? sgn : -sgn) * alphaCap;
            }

            // ── 主发矢量：把需求力矩反解成喷管角（τ_g = T·L·sinθ 单调可逆）──
            //    喷管优先（用本来就要喷的推力，边际工质为 0），姿控只吃差值；T=0 → 回退纯姿控。
            const float tauReq = alpha * (Const::PI / 180.f) * I;
            float tauG = 0.f;
            if (hasVec) {
                tauG = std::clamp(tauReq, -tauGMax, tauGMax);
                // c = asin(τ_g/(T·L))/limit；updateNozzleGimbal 内部再把 c 映射成 −c·limit
                updateNozzleGimbal(std::asin(tauG / (thrustN * L)) / limitRad, dt);
            } else {
                updateNozzleGimbal(0.f, dt);   // 无推力 / 无喷管 → 回中
            }
            // 姿控吃喷管覆盖不到的差值（无推力时即全量）：装了 RCS → 点火调度；没装 → 动量轮
            applyAttitudeTorque((tauReq - tauG) / (Const::PI / 180.f) / I, dt);
        } else {
            updateNozzleGimbal(0.f, dt);   // 目标与自身重合 → 无转向需求 → 回中
        }
    } else {
        updateNozzleGimbal(0.f, dt);       // 无转向指令 → 回中
    }

    return {};
}

// ============================================================
// 物理阶段准备（位姿推进在 ShipEntity::updateKinematics）
// ============================================================

void ShipEnemy::prepareStep(float dt) {
    // 死亡(含残骸)：执行核已停 → 熄火。残骸的位姿漂移由帧末 updateKinematics 照常推进。
    if (isDead()) m_thrustActive = false;
    submitExhaust();
}

// ============================================================
// 化学推进（从储罐抽 H2O 反应质量）
// ============================================================
// 质量流率 mdot = 油门 × maxThrust / Ve（火箭方程 F = mdot·Ve）。
// 实际能抽到多少抽多少（储罐耗尽 → 抽 0 → 无推力），推力按实际流率反推。
float ShipEnemy::applyThrustFromFluid(float dt, float throttle) {
    if (m_maxThrust_N <= 0.f || m_exhaustVelocity_mps <= 0.f) return 0.f;

    // 目标质量流率 → 本帧需求
    float mdot  = throttle * m_maxThrust_N / m_exhaustVelocity_mps;
    float drawn = m_fluid.draw(FluidType::H2O, mdot * dt);   // 实际抽到的反应质量
    if (drawn <= 0.f) return 0.f;

    // 按实际流率反推推力并施加：锚点与方向都取自 exhaustAnchor（已含矢量偏转）
    // ⇒ 偏轴施力自然产生转向力矩 τ = T·L·sinθ，与旋转分支的反解同源。
    // 无 Nozzle 模块 → 回退船中心 + 船尾向。
    float thrustN = (drawn / dt) * m_exhaustVelocity_mps;
    sf::Vector2f nPos, nDir;
    exhaustAnchor(nPos, nDir);
    applyForceAt(-nDir * thrustN, nPos);   // nDir = 排焰方向 → 推力取反
    m_thrustActive = true;   // 真的有工质流出 → 本帧点亮尾焰
    // fuelMass 不在此手写 —— 帧末 updateKinematics → recomputeMassFromFuel 统一推质心/惯量。
    return thrustN;
}

// ============================================================
// 尾焰提交（物理阶段；锚点与本帧渲染的船体同基准）
// ============================================================
// 形状规格见 SimpleExhaustRenderer.h 的 MakeTrapezoidPlume（与 RCS 共用同一条）。
void ShipEnemy::submitExhaust() {
    if (!m_exhaustFx || !m_thrustActive || isWreck()) return;

    // 锚点：喷管尾缘世界坐标 + 外法向（无 Nozzle 模块 → 回退船中心 + 船尾向）
    sf::Vector2f nPos, nDir;
    exhaustAnchor(nPos, nDir);
    if (m_hardware.nozzleTailHalfWidth <= 0.f) return;   // 短边为 0 → 画不出来

    m_exhaustFx->submit(MakeTrapezoidPlume(nPos, nDir, m_hardware.nozzleTailHalfWidth));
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

    // 导航用姿态/能力
    snap.angle           = angle;
    snap.angularVelocity = angularVelocity;
    snap.maxAccel_mps2   = (getTotalMass() > 0.f) ? (m_maxThrust_N / getTotalMass()) : 0.f;

    int totalMissiles = 0;
    for (const auto& slot : m_hardware.magazines) totalMissiles += slot.mag.totalCount();
    snap.missileCount = totalMissiles;
    snap.missileLaunchCapable = m_hardware.missileLaunchCapable();

    return snap;
}

// ============================================================
// 死亡判定
// ============================================================

bool ShipEnemy::canManeuver() const {
    // 引擎模块被摧毁 → 无力推进
    if (m_hardware.hasEngine && armor.IsModuleDestroyed(m_hardware.engineModuleId))
        return false;
    // 无反应质量（H2O）→ 无法产生推力（"无法达到目标加速度"）
    if (m_maxThrust_N > 0.f && m_fluid.getTotal(FluidType::H2O) <= 0.f)
        return false;
    return true;
}

bool ShipEnemy::isDead() const {
    // 战斗死亡 = 已无任何可作战的攻击模块 → 由 entityCleanup::run 转残骸。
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
