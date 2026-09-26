#include "EnemyFleetCommander.h"
#include "../core/Constants.h"   // Const::PI
#include <cmath>
#include <algorithm>

// ============================================================
// 参数（常数集中处，便于调；后续由"指挥官评估"取代）
// ============================================================
namespace {
// ── Orbit ──
constexpr float kOrbitRadiusMin = 800.f;    // 环绕半径下限 (m)
constexpr float kOrbitRadiusMax = 1800.f;   // 环绕半径上限 (m)
constexpr float kOrbitOmegaMin  = 0.08f;    // 环绕角速度下限 (rad/s)
constexpr float kOrbitOmegaMax  = 0.25f;    // 环绕角速度上限 (rad/s)

// ── Flythrough（一次攻击波）──
// 距离分段：安全距离(>danger) 加速 / 危险区(|s|<=danger) 滑行迎弹 / 脱离后反向加速。
constexpr float kFlyDangerRange = 3000.f;   // 危险距离：主武器射程（占位）(m)
constexpr float kFlySafeRange   = 15000.f;  // 重置后起点距离（安全距离，武器射程外）(m)
constexpr float kFlyResetRange  = 20000.f;  // 越过玩家多远后重置、准备下一波 (m)
constexpr float kFlyCruiseSpeed = 400.f;    // 危险区巡航速度 (m/s)

// ── Parallel（同航战）──
// 主力舰对炮距离应在 10km+ 级别；威胁距离取更大，进入后滑行迎弹。
constexpr float kParallelDist   = 12000.f;  // 舷侧站位/对炮距离 (m)
constexpr float kParallelThreatRange = 14000.f;  // 进入威胁距离：此后滑行迎弹 (m)
constexpr float kParallelThreatExit  = 15500.f;  // 脱出威胁距离（迟滞，防边界抖动）(m)

constexpr unsigned kRngSeed     = 20260926u;

sf::Vector2f norm(sf::Vector2f v) {
    float l = std::sqrt(v.x * v.x + v.y * v.y);
    return (l > 1e-6f) ? sf::Vector2f(v / l) : sf::Vector2f(1.f, 0.f);
}

// ── 职能 → 攻击模式（关卡固定分工；开发者在 LevelDef 里指定 FleetRole）──
//   Flag/Core = 主力线  → Parallel（同航铰住）
//   Screen    = 屏护    → Orbit（游走）
//   Support   = 支援/导弹船 → Flythrough（打了就跑）
FleetIntent intentForRole(FleetRole role) {
    switch (role) {
    case FleetRole::Flag:    return FleetIntent::Parallel;
    case FleetRole::Core:    return FleetIntent::Parallel;
    case FleetRole::Screen:  return FleetIntent::Orbit;
    case FleetRole::Support: return FleetIntent::Flythrough;
    }
    return FleetIntent::Orbit;
}

// 把 dir 绕原点旋转 deg（度）
sf::Vector2f rotateDeg(sf::Vector2f dir, float deg) {
    float r = deg * Const::PI / 180.f;
    float c = std::cos(r), s = std::sin(r);
    return sf::Vector2f(dir.x * c - dir.y * s, dir.x * s + dir.y * c);
}
}  // namespace

EnemyFleetCommander::EnemyFleetCommander()
    : m_rng(kRngSeed)
{
}

void EnemyFleetCommander::randomize(Plan& p, sf::Vector2f fleetCentroid, sf::Vector2f playerPos) {
    std::uniform_real_distribution<float> uni(0.f, 1.f);

    // intent 由职能决定（见 issueOrders 的 intentForRole），此处只随机参数
    p.orbitRadius = kOrbitRadiusMin + uni(m_rng) * (kOrbitRadiusMax - kOrbitRadiusMin);
    p.orbitOmega  = kOrbitOmegaMin  + uni(m_rng) * (kOrbitOmegaMax  - kOrbitOmegaMin);
    p.orbitDir    = (uni(m_rng) < 0.5f) ? 1.f : -1.f;
    p.theta       = uni(m_rng) * Const::TWO_PI;

    // 飞掠：初始穿越方向 = 舰队 → 玩家；起点距离 = 舰队到玩家的距离（至少安全距离）
    sf::Vector2f toPlayer = playerPos - fleetCentroid;
    p.ftDir = norm(toPlayer);
    p.ftS   = std::max(std::sqrt(toPlayer.x * toPlayer.x + toPlayer.y * toPlayer.y), kFlySafeRange);

    // 同航：相对玩家的固定舷侧偏移（随机方位、固定距离）
    std::uniform_real_distribution<float> ang(0.f, Const::TWO_PI);
    float a = ang(m_rng);
    p.parallelOffset = sf::Vector2f(std::cos(a), std::sin(a)) * kParallelDist;

    p.init = true;
}

void EnemyFleetCommander::newFlythroughRun(Plan& p, sf::Vector2f playerPos, sf::Vector2f fleetCentroid) {
    // 换一个方向再冲：以"舰队→玩家"为基准随机偏转
    std::uniform_real_distribution<float> ang(-60.f, 60.f);
    sf::Vector2f base = norm(playerPos - fleetCentroid);
    p.ftDir = rotateDeg(base, ang(m_rng));
    p.ftS   = kFlySafeRange;
}

void EnemyFleetCommander::issueOrders(const std::vector<FleetState>& states,
                                      const FleetWorld& world, float dt,
                                      std::vector<FleetOrder>& out) {
    // 舰队集合变化（新关卡）→ 重新随机
    if (m_plans.size() != states.size()) {
        m_plans.assign(states.size(), Plan{});
        for (std::size_t i = 0; i < m_plans.size(); ++i)
            randomize(m_plans[i], states[i].centroid, world.playerPos);
    }

    for (std::size_t i = 0; i < states.size(); ++i) {
        Plan& p = m_plans[i];
        // 模式由职能固定决定（关卡编组时设定 role）；参数仍随机（可选固定，见 randomize）
        p.intent = intentForRole(states[i].role);

        FleetOrder o;
        o.intent      = p.intent;
        o.targetId    = 0;              // 玩家（当前未使用）
        o.orbitDir    = p.orbitDir;
        o.weaponsFree = true;

        if (p.intent == FleetIntent::Orbit) {
            p.theta += p.orbitOmega * p.orbitDir * dt;
            const float c = std::cos(p.theta), s = std::sin(p.theta);
            o.anchor    = world.playerPos + p.orbitRadius * sf::Vector2f(c, s);
            o.anchorVel = world.playerVel
                        + p.orbitRadius * p.orbitOmega * p.orbitDir * sf::Vector2f(-s, c);
            // 向心加速度 = ω²·R，指向玩家（由引擎提供，PD 只补误差）
            o.anchorAccel = (world.playerPos - o.anchor) * (p.orbitOmega * p.orbitOmega);
            o.facing    = norm(world.playerPos - o.anchor);
            o.standoff  = p.orbitRadius;
        } else if (p.intent == FleetIntent::Flythrough) {
            // 目标速度分阶段：危险区外巡航，脱离后 0（反向加速）
            const float vTarget = (p.ftS > -kFlyDangerRange) ? kFlyCruiseSpeed : 0.f;
            // 锚点恒速前进：保证 s 走完航程 → 触发下一波（否则设 0 会冻住 s）
            p.ftS -= kFlyCruiseSpeed * dt;

            if (p.ftS < -kFlyResetRange)
                newFlythroughRun(p, world.playerPos, states[i].centroid);

            o.anchor      = world.playerPos + p.ftDir * p.ftS;
            o.anchorVel   = world.playerVel - p.ftDir * vTarget;
            o.anchorAccel = sf::Vector2f(0.f, 0.f);
            o.facing      = -p.ftDir;       // 前进方向
            o.standoff    = 0.f;
            // 危险区：滑行迎弹（不推进），脱离后 coast=false → 反向加速
            o.coast = (p.ftS <= kFlyDangerRange && p.ftS >= -kFlyDangerRange);
        } else {
            // Parallel（同航战）：按"威胁距离"分两段，避免在边界附近像苍蝇一样反复修正。
            //   外段：同步相对速度 + 占据舷侧站位（主动接近/匹配）。
            //   内段：像飞掠一样滑行迎弹——锚点跟随舰队自身，不再主动纠速，容忍小偏差。
            //   脱出（迟滞）后重新同步。
            sf::Vector2f toPlayer = world.playerPos - states[i].centroid;
            const float  dist = std::sqrt(toPlayer.x * toPlayer.x + toPlayer.y * toPlayer.y);

            if (!p.parallelInThreat && dist <= kParallelThreatRange) p.parallelInThreat = true;
            else if (p.parallelInThreat && dist >= kParallelThreatExit) p.parallelInThreat = false;

            if (!p.parallelInThreat) {
                o.anchor      = world.playerPos + p.parallelOffset;
                o.anchorVel   = world.playerVel;
                o.anchorAccel = sf::Vector2f(0.f, 0.f);
                o.facing      = norm(world.playerPos - o.anchor);
            } else {
                // 滑行：锚点=舰队自身（aDes≈0 → 不推进、船头对敌）
                o.anchor      = states[i].centroid;
                o.anchorVel   = states[i].meanVelocity;
                o.anchorAccel = sf::Vector2f(0.f, 0.f);
                o.facing      = norm(toPlayer);
                o.coast       = true;   // ★ 单舰不推进（否则各舰相对均值修正 → 屁股对敌加速）
            }
            o.standoff = kParallelDist;
        }

        out[i] = o;
    }
}
