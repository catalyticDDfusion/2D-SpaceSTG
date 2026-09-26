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

// ── Flythrough（飞掠 / 导弹突击）──
constexpr float kFlyCruiseSpeed = 400.f;    // 朝玩家的巡航接近速度 (m/s)
constexpr float kFlyPassOffset  = 2000.f;   // 偏移飞掠的横向 miss 距离 (m)
constexpr float kFlyResetSpeed  = 30.f;     // 脱离减速到此相对速度以下 → 重置再冲 (m/s)

// ── Parallel（同航战）──
// 站位在玩家舷侧并保持；相对速度带"接近+横向"，用前向锥约束禁反向/横船。
constexpr float kParallelDist    = 12000.f;  // 舷侧站位/对炮距离 (m)
constexpr float kParallelClose   = 120.f;    // 相对玩家的接近速度分量 (m/s)
constexpr float kParallelLateral = 40.f;     // 相对玩家的横向速度分量 (m/s，偏一点即可)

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

    p.ftRunInit = false;
    p.ftPast    = false;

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
            // 飞掠 / 导弹突击（同一回事：带弹船飞掠的目的之一就是丢弹）。
            // ★ 进入突击时【锁定航向】后直线飞过——不每帧重算"朝向玩家"，
            //   否则越过玩家瞬间方向翻转 → 疯狂前后转身加减速。
            const sf::Vector2f relV = states[i].meanVelocity - world.playerVel;
            // 正在远离 = d|玩家−质心|/dt > 0 = dot(r, 玩家速度 − 均速) > 0
            const bool separating = (toPlayer.x * (world.playerVel.x - states[i].meanVelocity.x)
                                   + toPlayer.y * (world.playerVel.y - states[i].meanVelocity.y)) > 0.f;

            o.anchor      = states[i].centroid;
            o.anchorAccel = sf::Vector2f(0.f, 0.f);

            if (p.ftPast) {
                // 脱离：目标速度=玩家速度（反向加速减速）；停稳后重置下一波
                o.anchorVel   = world.playerVel;
                o.facing      = p.ftRunDir;
                o.coast       = false;
                o.forwardCone = false;
                o.weaponsFree = false;
                if (std::sqrt(relV.x * relV.x + relV.y * relV.y) < kFlyResetSpeed) {
                    p.ftPast    = false;
                    p.ftRunInit = false;   // 重新锁定下一波航向
                }
            } else {
                // 突击：进入时锁定航向 = 瞄准玩家 + 横向偏移一个 miss 距离
                if (!p.ftRunInit) {
                    const sf::Vector2f perp(-dir.y, dir.x);
                    const sf::Vector2f aimPoint = world.playerPos + perp * (kFlyPassOffset * p.parallelCrossSign);
                    p.ftRunDir  = norm(aimPoint - states[i].centroid);
                    p.ftRunInit = true;
                }
                o.anchorVel   = world.playerVel + p.ftRunDir * kFlyCruiseSpeed;
                o.facing      = p.ftRunDir;
                o.coast       = false;
                o.forwardCone = false;
                o.weaponsFree = true;              // 突击段可丢弹（其余门控照旧）
                if (separating) p.ftPast = true;   // 越过 → 转脱离
            }
            o.standoff = kFlyPassOffset;

        } else {
            // Parallel（同航战）：站位在玩家舷侧；相对速度 = 接近 + 横向（不严格为 0）。
            //   前向锥约束由 Station 承载（EnemyCmd 施加）：禁反向/明显横船。
            //   越过玩家后 coneDir 反向 → 其"前向"即背对原运动方向 → 自然反向减速。
            const sf::Vector2f perp(-dir.y, dir.x);
            o.anchor      = world.playerPos + p.parallelOffset;
            o.anchorVel   = world.playerVel
                          + dir * kParallelClose
                          + perp * (kParallelLateral * p.parallelCrossSign);
            o.anchorAccel = sf::Vector2f(0.f, 0.f);
            o.facing      = dir;
            o.coast       = false;
            o.forwardCone = true;
            o.coneDir     = dir;
            o.standoff    = kParallelDist;
        }

        out[i] = o;
    }
}
