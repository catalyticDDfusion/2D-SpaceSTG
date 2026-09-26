#include "EnemyFleetCommander.h"
#include "../core/Constants.h"   // Const::PI
#include <cmath>

// ============================================================
// 随机参数范围（常数集中处，便于调；后续由"指挥官评估"取代）
// ============================================================
namespace {
constexpr float kOrbitRadiusMin = 800.f;    // 环绕半径下限 (m)
constexpr float kOrbitRadiusMax = 1800.f;   // 环绕半径上限 (m)
constexpr float kOrbitOmegaMin  = 0.08f;    // 环绕角速度下限 (rad/s)
constexpr float kOrbitOmegaMax  = 0.25f;    // 环绕角速度上限 (rad/s)
constexpr float kFtSpeedMin     = 150.f;    // 飞掠速度下限 (m/s)
constexpr float kFtSpeedMax     = 300.f;    // 飞掠速度上限 (m/s)
constexpr float kFtRange        = 3000.f;   // 飞掠航线半长 (m)：从 +range 穿越到 −range
constexpr unsigned kRngSeed     = 20260926u;

sf::Vector2f norm(sf::Vector2f v) {
    float l = std::sqrt(v.x * v.x + v.y * v.y);
    return (l > 1e-6f) ? sf::Vector2f(v / l) : sf::Vector2f(1.f, 0.f);
}
}  // namespace

EnemyFleetCommander::EnemyFleetCommander()
    : m_rng(kRngSeed)
{
}

void EnemyFleetCommander::randomizeFlythroughDir(Plan& p) {
    std::uniform_real_distribution<float> ang(0.f, Const::TWO_PI);
    float a = ang(m_rng);
    p.ftDir = sf::Vector2f(std::cos(a), std::sin(a));
}

void EnemyFleetCommander::randomize(Plan& p) {
    std::uniform_real_distribution<float> uni(0.f, 1.f);

    p.intent = (uni(m_rng) < 0.5f) ? FleetIntent::Orbit : FleetIntent::Flythrough;

    p.orbitRadius = kOrbitRadiusMin + uni(m_rng) * (kOrbitRadiusMax - kOrbitRadiusMin);
    p.orbitOmega  = kOrbitOmegaMin  + uni(m_rng) * (kOrbitOmegaMax  - kOrbitOmegaMin);
    p.orbitDir    = (uni(m_rng) < 0.5f) ? 1.f : -1.f;
    p.theta       = uni(m_rng) * Const::TWO_PI;

    randomizeFlythroughDir(p);
    p.ftS     = kFtRange;
    p.ftSpeed = kFtSpeedMin + uni(m_rng) * (kFtSpeedMax - kFtSpeedMin);

    p.init = true;
}

void EnemyFleetCommander::issueOrders(const std::vector<FleetState>& states,
                                      const FleetWorld& world, float dt,
                                      std::vector<FleetOrder>& out) {
    // 舰队集合变化（新关卡）→ 重新随机
    if (m_plans.size() != states.size()) {
        m_plans.assign(states.size(), Plan{});
        for (Plan& p : m_plans) randomize(p);
    }

    for (std::size_t i = 0; i < states.size(); ++i) {
        Plan& p = m_plans[i];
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
            o.facing    = norm(world.playerPos - o.anchor);
            o.standoff  = p.orbitRadius;
        } else {
            // 飞掠：锚点沿 ftDir 从玩家一侧穿越到另一侧，过点后重置并换向
            p.ftS -= p.ftSpeed * dt;
            if (p.ftS < -kFtRange) {
                p.ftS = kFtRange;
                randomizeFlythroughDir(p);
            }
            o.anchor    = world.playerPos + p.ftDir * p.ftS;
            o.anchorVel = world.playerVel + p.ftDir * (-p.ftSpeed);
            o.facing    = p.ftDir;
            o.standoff  = 0.f;
        }

        out[i] = o;
    }
}
