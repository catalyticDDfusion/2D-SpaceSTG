#include "EnemyFleetCommander.h"
#include "../core/Constants.h"   // Const::PI / TWO_PI
#include <cmath>

// ============================================================
// 参数（常数集中处，便于调）
// ============================================================
namespace {
constexpr float kOrbitRadius = 12000.f;   // 环绕半径 = 对炮距离 (m)
constexpr float kOrbitOmega  = 0.03f;     // 环绕角速度 (rad/s) → 切向速度 ≈ 360 m/s

constexpr float kFlyCruiseSpeed = 400.f;  // 朝目标的巡航接近速度 (m/s)
constexpr float kFlyPassOffset  = 2000.f; // 偏移飞掠的横向 miss 距离 (m)
constexpr float kFlyLeadTime    = 10.f;   // ★ 预瞄提前时间 (s)：瞄准点 = 玩家 + 玩家速度×t（带提前量）
constexpr float kFlyResetSpeed  = 30.f;   // 脱离减速到此相对速度以下 → 重置再冲 (m/s)

constexpr unsigned kRngSeed = 20260926u;

sf::Vector2f norm(sf::Vector2f v) {
    float l = std::sqrt(v.x * v.x + v.y * v.y);
    return (l > 1e-6f) ? sf::Vector2f(v / l) : sf::Vector2f(1.f, 0.f);
}

FleetIntent intentForRole(FleetRole role) {
    switch (role) {
    case FleetRole::Flag:    return FleetIntent::Orbit;
    case FleetRole::Core:    return FleetIntent::Orbit;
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

    p.orbitDir = (uni(m_rng) < 0.5f) ? 1.f : -1.f;
    p.theta    = uni(m_rng) * Const::TWO_PI;

    p.ftRunInit = false;
    p.ftPast    = false;
    p.passSide  = (uni(m_rng) < 0.5f) ? 1.f : -1.f;
}

void EnemyFleetCommander::issueOrders(const std::vector<FleetState>& states,
                                      const FleetWorld& world, float dt,
                                      std::vector<FleetOrder>& out) {
    if (m_plans.size() != states.size()) {
        m_plans.assign(states.size(), Plan{});
        for (Plan& p : m_plans) randomize(p);
    }

    for (std::size_t i = 0; i < states.size(); ++i) {
        Plan& p = m_plans[i];
        p.intent = intentForRole(states[i].role);

        FleetOrder o;
        o.weaponsFree = true;

        sf::Vector2f toPlayer = world.playerPos - states[i].centroid;
        const sf::Vector2f dir = norm(toPlayer);

        if (p.intent == FleetIntent::Orbit) {
            p.theta += kOrbitOmega * p.orbitDir * dt;
            const float c = std::cos(p.theta), s = std::sin(p.theta);
            o.anchor    = world.playerPos + kOrbitRadius * sf::Vector2f(c, s);
            o.anchorVel = world.playerVel
                        + kOrbitRadius * kOrbitOmega * p.orbitDir * sf::Vector2f(-s, c);
            o.anchorAccel = (world.playerPos - o.anchor) * (kOrbitOmega * kOrbitOmega);
            o.facing    = norm(world.playerPos - o.anchor);

        } else {
            // Flythrough / 导弹突击：锁定航向直线飞过；突击段丢弹；越过反向减速，停稳重置。
            const sf::Vector2f relV = states[i].meanVelocity - world.playerVel;
            const bool separating = (toPlayer.x * (world.playerVel.x - states[i].meanVelocity.x)
                                   + toPlayer.y * (world.playerVel.y - states[i].meanVelocity.y)) > 0.f;

            o.anchor      = states[i].centroid;
            o.anchorAccel = sf::Vector2f(0.f, 0.f);

            if (p.ftPast) {
                o.anchorVel   = world.playerVel;
                o.facing      = p.ftRunDir;
                o.weaponsFree = false;
                o.forwardCone = true;    // 船头偏朝玩家（此时玩家在身后 → 即反向减速）
                o.coneDir     = dir;
                if (std::sqrt(relV.x * relV.x + relV.y * relV.y) < kFlyResetSpeed) {
                    p.ftPast    = false;
                    p.ftRunInit = false;
                }
            } else {
                if (!p.ftRunInit) {
                    const sf::Vector2f perp(-dir.y, dir.x);
                    const sf::Vector2f leadPoint = world.playerPos + world.playerVel * kFlyLeadTime;
                    const sf::Vector2f aimPoint  = leadPoint + perp * (kFlyPassOffset * p.passSide);
                    p.ftRunDir  = norm(aimPoint - states[i].centroid);
                    p.ftRunInit = true;
                }
                o.anchorVel   = world.playerVel + p.ftRunDir * kFlyCruiseSpeed;
                o.facing      = p.ftRunDir;
                o.weaponsFree = true;              // 突击段可丢弹（其余门控照旧）
                o.forwardCone = true;              // 船头偏朝玩家（禁反向/明显横船）
                o.coneDir     = dir;
                if (separating) p.ftPast = true;   // 越过 → 转脱离
            }
        }

        out[i] = o;
    }
}
