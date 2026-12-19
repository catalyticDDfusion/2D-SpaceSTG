#include "Missile.h"
#include "core/Constants.h"   // Const::PI
#include "../world/effects.h"
#include "../world/SimpleExhaustRenderer.h"
#include "../system/weapon/warhead/Warhead.h"   // detonateWarhead / DetonationContext
#include <cmath>
#include <algorithm>
#include <cstdlib>

#include "core/Nagv.h"

namespace {
// 角度差回绕到 [-180, 180)
float wrapDeg180(float d) {
    d = std::fmod(d + 180.f, 360.f);
    if (d < 0.f) d += 360.f;
    return d - 180.f;
}

constexpr float kSideDeadband_mps = 0.1f;   // 侧推换向死区：|v_perp| 小于此值不点火

// 发射装订时的目标导引比随机幅度：目标值在基础 navGain 的 [80%, 120%] 内均匀取值。
constexpr float kNavGainSpread = 0.20f;

// ── 尾焰（临时模型）：挂在弹底、短边 = 弹短边的一半 ──
// ★ 与渲染用三角模型同一口径（硬编码：弹长 2 m、弹底宽 0.2 m）：
//   nozzlePos 距弹心 kPlumeNozzleOffset_m（= 弹底），梯形短边 = 2·nearHalf = kPlumeShortSide_m。
// ★ 尾焰长度仍随推力变化（3~11 m），半角 45° 不变。
constexpr float kPlumeNozzleOffset_m = 1.0f;   // 弹心 → 弹底 (m)
constexpr float kPlumeShortSide_m    = 0.1f;   // 尾焰短边 (m) = 弹底宽 0.2 m 的一半

// ── 拖尾（纯视觉）：kTrailPoints 个采样点覆盖 kTrailWindow_s 的轨迹（常量在 Missile.h）──
}  // namespace

// 稳定唯一 ID 计数器
unsigned long long Missile::s_nextId = 1;

Missile::Missile(sf::Vector2f pos, sf::Vector2f vel, int ownerType,
                 Body* target,
                 const MissileAmmoType& ammo, const LaunchCommand& cmd)
    : Rocket(pos, vel,
             ammo.dryMass_kg + (ammo.warhead() ? ammo.warhead()->mass_kg : 0.f),
             Rocket::Config{
               .maxThrust_N         = ammo.thrust_N,
               .exhaustVelocity_mps = ammo.exhaustVelocity_mps,
               .propellantMass_kg   = ammo.propellantMass_kg
             })
    , ownerType(ownerType)
    , m_warhead(ammo.warhead())   // ★ 弹种引用表项名，发射时解析成表指针（表和进程同寿）
    , m_target(target)
    , m_mission(cmd.mission)
    , m_fuze(ammo.fuze)
    , m_proxFuseDist(ammo.proxDist)
    , m_contactStandoff(kMissileContactStandoff)
    , m_aimPoint(cmd.aimPoint)
    , m_aimSource(cmd.aimSource)
    , m_batchId(cmd.batchId)
    , m_bodyLength(ammo.bodyLength)
    , m_bodyWidth(ammo.bodyWidth)
    , m_rcsAngAccel_dps2(ammo.rcsAngAccel_dps2)
    , m_sideThrust_N(ammo.sideThrust_N)
    , m_id(s_nextId++)
{
    // 初始弹体朝向 = 发射速度方向；RCS 从这里开始转，而不是从 0° 开始
    const float v2 = velocity.x * velocity.x + velocity.y * velocity.y;
    angle = (v2 > 1e-9f) ? std::atan2(velocity.y, velocity.x) * 180.f / Const::PI : 0.f;
    angularVelocity = 0.f;

    const float u = static_cast<float>(rand()) / static_cast<float>(RAND_MAX);
    m_targetNavGain = ammo.navGain * (1.f + kNavGainSpread * (2.f * u - 1.f));
    m_initialPropellantMass_kg = ammo.propellantMass_kg;
    m_navGain = (m_mission == Mission::AntiShip) ? 0.f : m_targetNavGain;

    float hl = ammo.bodyLength * 0.5f;
    float hw = ammo.bodyWidth  * 0.5f;
    m_armor.AddLayer(ammo.bodyScheme, ammo.bodyThickness);
    m_armor.AddHullPlate(0, { 0.f, -hl }, {-hw, hl});   // 左刃
    m_armor.AddHullPlate(0, {-hw, hl}, { hw, hl});       // 后底
    m_armor.AddHullPlate(0, { hw, hl}, { 0.f, -hl});     // 右刃
    m_armor.SetPosition(position);
    m_armor.SetVelocity(velocity);
}

void Missile::update(float deltaTime, sf::Vector2f playerPos) {
    if (m_destroyed) return;
    m_engineIgnitionDelay_s = std::max(0.f, m_engineIgnitionDelay_s - deltaTime);
    const bool engineOn = (m_engineIgnitionDelay_s <= 0.f);
    sf::Vector2f targetPos(0.f, 0.f);
    sf::Vector2f targetVel(0.f, 0.f);
    bool hasTarget = false;

    if (m_target && !m_target->isDead()) {
        targetPos = m_target->getPosition();
        targetVel = m_target->getVelocity();
        hasTarget = true;
    }

    const bool rcsActive = m_rcsAngAccel_dps2 > 0.f;
    const bool hasSide   = m_sideThrust_N >= 0.f;
    const bool hasFuel   = getPropellantMass() > 0.f;

    // 反舰弹：剩余燃料 100%→50% 时导引率从 0 线性升至目标值，之后保持目标值。
    // 拦截弹不参与该 ramp，继续使用发射时确定的恒定目标值。
    if (m_mission == Mission::AntiShip) {
        const float fuelUsed = (m_initialPropellantMass_kg > 0.f)
            ? std::clamp(1.f - getPropellantMass() / m_initialPropellantMass_kg, 0.f, 1.f)
            : 1.f;
        const float gainRatio = std::clamp(fuelUsed / kAntiShipFullGainFuelUsed, 0.f, 1.f);
        m_navGain = m_targetNavGain * gainRatio;
    }

    // 制导只给"意图方向"（想指向哪），不直接作为推力方向。
    sf::Vector2f intentDir(0.f, 0.f);
    if (hasTarget) {
        intentDir = hasSide ? (targetPos - position)
                            : missileAi(position, velocity, targetPos, targetVel, m_navGain);
    } else {
        // ★ 驾束制导：每帧从动态源读取当前鼠标位置
        if (m_aimSource)
            m_aimPoint = *m_aimSource;
        if (m_aimPoint.x != 0.f || m_aimPoint.y != 0.f)
            intentDir = mouseChase(position, m_aimPoint);
    }

    const float dirLen2 = intentDir.x * intentDir.x + intentDir.y * intentDir.y;
    const bool hasDir = dirLen2 > 0.0001f;

    // 虚拟 RCS：先把弹体转向意图方向；主推力随后沿弹体轴（物理）。
    if (hasDir) {
        const float desiredDeg = std::atan2(intentDir.y, intentDir.x) * 180.f / Const::PI;
        updateRcs(desiredDeg, deltaTime);
    } else {
        angularVelocity = 0.f;
    }

    const float bodyRad = angle * Const::PI / 180.f;
    const sf::Vector2f bodyDir{ std::cos(bodyRad), std::sin(bodyRad) };

    if (engineOn && hasFuel && hasDir) {
        auto result = thrust(deltaTime, 1.0f, bodyDir);
        if (result.active && m_exhaust) {
            SimpleExhaustState es;
            es.nozzlePos    = position - bodyDir * kPlumeNozzleOffset_m;  // 贴在弹底
            es.direction    = -bodyDir;
            es.length       = 3.f + 8.f * (result.thrustForce_N / getMaxThrust());
            es.halfAngleDeg = 45.f;               // 斜边与轴向 45°
            es.nearHalf     = kPlumeShortSide_m * 0.5f;   // 梯形短边 = 2·nearHalf
            es.opacity      = 0.8f;
            es.color        = sf::Color::White;
            es.active       = true;
            m_exhaust->submit(es);
        }
    }

    // 侧推导弹：主推力只朝目标，横向由弹体实际法向的侧推负责。
    // 取目标相对速度的 LOS 垂直分量 v_perp；满侧推朝 +v_perp（减小它），死区 0.1 m/s。
    if (engineOn && hasSide && hasTarget && m_sideThrust_N > 0.f && hasDir) {
        const float invLen = 1.f / std::sqrt(dirLen2);
        const sf::Vector2f u{ intentDir.x * invLen, intentDir.y * invLen };
        const sf::Vector2f vRel{ targetVel.x - velocity.x, targetVel.y - velocity.y };
        const float vDotU = vRel.x * u.x + vRel.y * u.y;
        const sf::Vector2f vPerp{ vRel.x - vDotU * u.x, vRel.y - vDotU * u.y };
        const float perp2 = vPerp.x * vPerp.x + vPerp.y * vPerp.y;
        if (perp2 >= kSideDeadband_mps * kSideDeadband_mps) {
            const float ar = angle * Const::PI / 180.f;
            sf::Vector2f n{ -std::sin(ar), std::cos(ar) };   // 弹体实际法向
            if (n.x * vPerp.x + n.y * vPerp.y < 0.f) { n.x = -n.x; n.y = -n.y; }
            ApplyRocketThrust(*this, deltaTime, 1.0f, n, m_propellantMass_kg,
                              m_sideThrust_N, getExhaustVelocity());
        }
    }

    if (getPropellantMass() <= 0.f) {
        selfDestructTimer += deltaTime;
        if (!rcsActive) angularVelocity = 0.f;   // 无 RCS 时燃尽即停转
    }

    if (m_targetDied) {
        m_noTargetTimer += deltaTime;
        if (m_noTargetTimer > 3.f)
            m_destroyed = true;  // 目标死后 3s 自毁（不放粒子）
    }

    if (hasTarget && isInterceptor()) {
        sf::Vector2f toTarget = targetPos - position;
        sf::Vector2f relVel   = velocity - targetVel;
        float dot = toTarget.x * relVel.x + toTarget.y * relVel.y;
        if (dot < 5.f) {  // 不再接近目标 → 废了
            m_wastedTimer += deltaTime;
            if (m_wastedTimer > 3.f)
                m_destroyed = true;  // 飞越目标，直接消失（不放粒子）
        } else {
            m_wastedTimer = 0.f;
        }
    }

    // 拖尾采样：直接记录【相对玩家】的位置（视觉效应跟随玩家，不占以太系精度）。
    m_trailTimer += deltaTime;
    if (m_trailTimer >= kTrailInterval_s) {
        m_trailTimer -= kTrailInterval_s;
        m_trail[m_trailNext] = position - playerPos;
        m_trailNext = (m_trailNext + 1) % kTrailPoints;
        if (m_trailCount < kTrailPoints) ++m_trailCount;
    }
}

// 拖尾采样点读取：环形缓冲按时间顺序展开（0 = 最旧）。存的是【相对玩家】的坐标。
sf::Vector2f Missile::trailAt(int i) const {
    if (i < 0 || i >= m_trailCount) return position;
    const int first = (m_trailNext - m_trailCount + kTrailPoints) % kTrailPoints;
    return m_trail[(first + i) % kTrailPoints];
}

// 虚拟 RCS：无外力矩，θ̈ = α（|α| ≤ a）；按时间最优 bang-bang 解析积分。// 目标停在 desired、ω=0；误差 → 加速/减速切换，tick 内能停则精确落在目标。
void Missile::updateRcs(float desiredDeg, float dt) {
    const float a = m_rcsAngAccel_dps2;
    if (a <= 0.f) return;   // 无 RCS：不产生角加速度，弹体朝向不变

    const float delta = wrapDeg180(desiredDeg - angle);
    const float s = (delta >= 0.f) ? 1.f : -1.f;
    const float d = std::fabs(delta);
    float v = angularVelocity * s;          // 朝目标方向的角速度

    if (d < 1e-6f && std::fabs(v) < 1e-6f) { angularVelocity = 0.f; return; }

    // 已经太快（会在目标前停不住）：先全力制动；停下后下一 tick 再回来
    if (v > 0.f && d < v * v / (2.f * a)) {
        const float tStop = v / a;
        const float t = std::min(dt, tStop);
        angle += s * (v * t - 0.5f * a * t * t);
        v -= a * t;
        angularVelocity = s * v;
        return;
    }

    // 加速到切换曲线
    const float tAccel = (-v + std::sqrt(a * d + 0.5f * v * v)) / a;
    const float t1 = std::min(dt, tAccel);
    float travel = v * t1 + 0.5f * a * t1 * t1;
    v += a * t1;
    if (dt <= tAccel) {
        angle += s * travel;
        angularVelocity = s * v;
        return;
    }

    // 减速段：本 tick 能完成 → 精确落在目标
    const float tBrake = v / a;
    const float t2 = std::min(dt - tAccel, tBrake);
    travel += v * t2 - 0.5f * a * t2 * t2;
    if (t2 >= tBrake) {
        angle = desiredDeg;
        angularVelocity = 0.f;
        return;
    }
    v -= a * t2;
    angle += s * travel;
    angularVelocity = s * v;
}

void Missile::updateKinematics(float deltaTime) {
    Rocket::commitStep(deltaTime);
    m_armor.SetPosition(position);
    m_armor.SetVelocity(velocity);
    m_armor.SetRotation(angle+90.f);
}

void Missile::destroy() {
    m_destroyed = true;
    if (m_particles) {
        float totalMass = getTotalMass();
        int count = static_cast<int>(std::sqrt(totalMass) * 2.f);
        if (count < 5)  count = 5;
        if (count > 200) count = 200;
        float speed = std::sqrt(velocity.x * velocity.x + velocity.y * velocity.y);
        m_particles->emit(
            position, velocity,
            sf::Vector2f(0.f, -1.f),
            360.f,
            speed * 0.3f, 50.f,
            count,
            0.8f, 0.3f,
            sf::Color::White, sf::Color(255, 240, 180)
        );
    }
}

bool Missile::resolveProximityFuse(const std::vector<ArmorSystem*>& allTargets,
                                  IProjectileSink* projectiles, float dt) {
    if (m_fuze != FuzeMode::Proximity) return false;
    if (!m_target || m_target->isDead()) return false;
    ArmorSystem* tgtArmor = m_target->getArmorSystem();
    if (!tgtArmor) return false;

    sf::Vector2f tc = m_target->getPosition();
    sf::FloatRect tb = m_target->getBounds();
    float targetSize = (tb.size.x > tb.size.y) ? tb.size.x : tb.size.y;
    float triggerR = targetSize + m_proxFuseDist;

    // 外推“本 tick 末运动学更新将要执行的那一步”的落点 = position + v·dt
    const sf::Vector2f nextPos = position + velocity * dt;
    float nd2 = (nextPos.x - tc.x) * (nextPos.x - tc.x)
              + (nextPos.y - tc.y) * (nextPos.y - tc.y);
    if (nd2 < triggerR * triggerR) {
        detonate(allTargets, projectiles);
        return true;
    }
    return false;
}

void Missile::detonate(const std::vector<ArmorSystem*>& armorTargets,
                       IProjectileSink* projectiles) {
    // 就近引爆：爆心 = 当前位置，弹柱朝向 = 速度方向
    sf::Vector2f dir = velocity;
    const float len2 = dir.x * dir.x + dir.y * dir.y;
    dir = (len2 > 0.0001f) ? dir / std::sqrt(len2) : sf::Vector2f(1.f, 0.f);
    detonate(position, dir, armorTargets, projectiles);
}

void Missile::detonate(sf::Vector2f hitPoint, sf::Vector2f flightDir,
                       const std::vector<ArmorSystem*>& armorTargets,
                       IProjectileSink* projectiles) {
    m_destroyed = true;
    m_detonated = true;   // 起爆（区别于 destroy()：被拦截打爆不触发批次连锁）

    DetonationContext ctx{
        hitPoint, velocity, flightDir, ownerType,
        m_bodyWidth, getTotalMass(),
        armorTargets, projectiles
    };
    if (m_warhead) detonateWarhead(*m_warhead, ctx);

    // 弹体碎解粒子：核弹由闪屏取代，其余都放。
    if (!m_warhead || m_warhead->kind != WarheadDef::Kind::Nuclear)
        destroy();
}

bool Missile::isDead() const {
    if (m_destroyed) return true;
    if (getPropellantMass() <= 0.f && selfDestructTimer >= 5.0f) return true;
    // 任意一片甲片破甲超过脆弱阈值(5%, 与储罐同源) → 命中即失效。
    for (const auto& plate : m_armor.GetPlates()) {
        if (plate.DestroyedRatio() > FragileBreachThreshold()) return true;
    }
    return false;
}

sf::FloatRect Missile::getBounds() const { return m_armor.GetAABB(); }

sf::FloatRect Missile::GetSweptAABB(float dt) const {
    // 半宽 = max(2×弹长, |vx*dt|)，即使导弹旋转也能兜住
    float halfExtent = m_bodyLength * 2.f;
    float halfW = std::max(halfExtent, std::abs(velocity.x * dt));
    float halfH = std::max(halfExtent, std::abs(velocity.y * dt));

    sf::Vector2f end = position + velocity * dt;
    float x0 = std::min(position.x, end.x) - halfW;
    float y0 = std::min(position.y, end.y) - halfH;
    float x1 = std::max(position.x, end.x) + halfW;
    float y1 = std::max(position.y, end.y) + halfH;
    return sf::FloatRect({x0, y0}, {x1 - x0, y1 - y0});
}
