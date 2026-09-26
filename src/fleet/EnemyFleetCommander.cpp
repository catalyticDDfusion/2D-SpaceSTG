#include "EnemyFleetCommander.h"
#include "../core/Constants.h"   // Const::PI / TWO_PI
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

// ── Flythrough（飞掠）──
constexpr float kFlyDangerRange = 3000.f;   // 危险距离：主武器射程（占位）(m)
constexpr float kFlyCruiseSpeed = 400.f;    // 朝玩家的巡航接近速度 (m/s)
constexpr float kFlyResetSpeed  = 30.f;     // 脱离减速到此相对速度以下 → 重置再冲 (m/s)

// ── Parallel（同航战）──
constexpr float kParallelDist        = 12000.f;  // 舷侧站位/对炮距离 (m)
// 威胁距离必须【小于】站位距离：先接近到站位，只有真被贴脸(内圈)才滑行迎弹。
constexpr float kParallelThreatRange = 9000.f;   // 进入威胁距离：此后滑行迎弹 (m)
constexpr float kParallelThreatExit  = 10500.f;  // 脱出威胁距离（迟滞）(m)
constexpr float kParallelClose       = 30.f;     // 相对玩家的接近速度分量 (m/s)
constexpr float kParallelLateral     = 80.f;     // 相对玩家的横向速度分量 (m/s)

constexpr unsigned kRngSeed = 20260926u;

sf::Vector2f norm(sf::Vector2f v) {
    float l = std::sqrt(v.x * v.x + v.y * v.y);
    return (l > 1e-6f) ? sf::Vector2f(v / l) : sf::Vector2f(1.f, 0.f);
}

// ── 职能 → 攻击模式（关卡固定分工）──
//   Flag/Core=主力线 → Parallel（同航铰住）；Screen=屏护 → Orbit；Support=支援 → Flythrough
FleetIntent intentForRole(FleetRole role) {
    switch (role) {
    case FleetRole::Flag:    return FleetIntent::Parallel;
    case FleetRole::Core:    return FleetIntent::Parallel;
    case FleetRole::Screen:  return FleetIntent::Orbit;
    case FleetRole::Support: return FleetIntent::Flythrough;
    }
    return FleetIntent::Orbit;
}
}  // namespace

EnemyFleetCommander::EnemyFleetCommander()
    : m_rng(kRngSeed)
{
}

void EnemyFleetCommander::randomize(Plan& p) {
    std::uniform_real_distribution<float> uni(0.f, 1.f);

    p.orbitRadius = kOrbitRadiusMin + uni(m_rng) * (kOrbitRadiusMax - kOrbitRadiusMin);
    p.orbitOmega  = kOrbitOmegaMin  + uni(m_rng) * (kOrbitOmegaMax  - kOrbitOmegaMin);
    p.orbitDir    = (uni(m_rng) < 0.5f) ? 1.f : -1.f;
    p.theta       = uni(m_rng) * Const::TWO_PI;

    p.ftPastDanger = false;

    p.parallelCrossSign = (uni(m_rng) < 0.5f) ? 1.f : -1.f;
    const float a = uni(m_rng) * Const::TWO_PI;
    p.parallelOffset = sf::Vector2f(std::cos(a), std::sin(a)) * kParallelDist;

    p.init = true;
}

void EnemyFleetCommander::issueOrders(const std::vector<FleetState>& states,
                                      const FleetWorld& world, float dt,
                                      std::vector<FleetOrder>& out) {
    // 舰队集合变化（新关卡）→ 重新随机参数
    if (m_plans.size() != states.size()) {
        m_plans.assign(states.size(), Plan{});
        for (Plan& p : m_plans) randomize(p);
    }

    for (std::size_t i = 0; i < states.size(); ++i) {
        Plan& p = m_plans[i];
        p.intent = intentForRole(states[i].role);   // 模式由职能固定决定

        FleetOrder o;
        o.targetId    = 0;              // 玩家（当前未使用）
        o.orbitDir    = p.orbitDir;
        o.weaponsFree = true;

        sf::Vector2f toPlayer = world.playerPos - states[i].centroid;
        const float  dist = std::sqrt(toPlayer.x * toPlayer.x + toPlayer.y * toPlayer.y);
        const sf::Vector2f dir = norm(toPlayer);

        if (p.intent == FleetIntent::Orbit) {
            p.theta += p.orbitOmega * p.orbitDir * dt;
            const float c = std::cos(p.theta), s = std::sin(p.theta);
            o.anchor    = world.playerPos + p.orbitRadius * sf::Vector2f(c, s);
            o.anchorVel = world.playerVel
                        + p.orbitRadius * p.orbitOmega * p.orbitDir * sf::Vector2f(-s, c);
            o.anchorAccel = (world.playerPos - o.anchor) * (p.orbitOmega * p.orbitOmega);
            o.facing    = norm(world.playerPos - o.anchor);
            o.standoff  = p.orbitRadius;

        } else if (p.intent == FleetIntent::Flythrough) {
            // 速度指令式飞掠：朝玩家方向飞（不抢跑），滑行迎弹，脱离后反向加速。
            o.anchor = states[i].centroid;   // 位置锚点=舰队自身（无位置拉扯，避免落后于锚点）
            o.facing = dir;
            o.anchorAccel = sf::Vector2f(0.f, 0.f);

            if (dist <= kFlyDangerRange) {
                // 危险区：滑行迎弹（不推进）
                p.ftPastDanger = true;
                o.anchorVel = states[i].meanVelocity;
                o.coast     = true;
            } else if (!p.ftPastDanger) {
                // 接近：以相对玩家的巡航速度朝玩家飞
                o.anchorVel = world.playerVel + dir * kFlyCruiseSpeed;
                o.coast     = false;
            } else {
                // 脱离：目标速度=玩家速度（反向加速减速）
                o.anchorVel = world.playerVel;
                o.coast     = false;
                const sf::Vector2f relV = states[i].meanVelocity - world.playerVel;
                if (std::sqrt(relV.x * relV.x + relV.y * relV.y) < kFlyResetSpeed)
                    p.ftPastDanger = false;   // 已减速 → 准备下一波
            }
            o.standoff = kFlyDangerRange;

        } else {
            // Parallel（同航战）：站位在玩家舷侧；相对速度 = 接近 + 横向（不严格为 0）。
            if (!p.parallelInThreat && dist <= kParallelThreatRange) p.parallelInThreat = true;
            else if (p.parallelInThreat && dist >= kParallelThreatExit) p.parallelInThreat = false;

            o.facing = dir;
            o.anchorAccel = sf::Vector2f(0.f, 0.f);
            if (!p.parallelInThreat) {
                const sf::Vector2f perp(-dir.y, dir.x);
                o.anchor    = world.playerPos + p.parallelOffset;
                o.anchorVel = world.playerVel
                            + dir * kParallelClose
                            + perp * (kParallelLateral * p.parallelCrossSign);
                o.coast     = false;
            } else {
                // 威胁距离内：滑行迎弹（保留此前建立的相对速度，含横向）
                o.anchor      = states[i].centroid;
                o.anchorVel   = states[i].meanVelocity;
                o.coast       = true;
            }
            o.standoff = kParallelDist;
        }

        out[i] = o;
    }
}
