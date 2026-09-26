#include "EnemyFleetCommander.h"
#include "../core/Constants.h"   // Const::PI / TWO_PI
#include <cmath>
#include <algorithm>

// ============================================================
// 参数（常数集中处，便于调）
// ============================================================
namespace {
// ── Orbit（主力战斗线：定距环绕）──
constexpr float kOrbitRadius = 12000.f;   // 环绕半径 = 对炮距离 (m)
// ★ 环绕是"持续向心推力"→ 直接决定油耗。按期望向心加速度定角速度 ω=√(a/R)，
//   别用固定 ω（ω=0.03 时 a=ω²R≈10.8 m/s²，几乎顶满引擎，一圈烧干）。
constexpr float kOrbitAccel  = 1.0f;      // 期望向心加速度 (m/s²)，占满油门 ~10% → 省油

// ── Flythrough（飞掠 / 导弹突击）──
constexpr float kFlyCruiseSpeed = 400.f;  // 朝目标的巡航接近速度 (m/s)
constexpr float kFlyPassOffset  = 2000.f; // 偏移飞掠的横向 miss 距离 (m)
constexpr float kFlyResetSpeed  = 30.f;   // 脱离减速到此相对速度以下 → 重置再冲 (m/s)

constexpr unsigned kRngSeed = 20260926u;

sf::Vector2f norm(sf::Vector2f v) {
    float l = std::sqrt(v.x * v.x + v.y * v.y);
    return (l > 1e-6f) ? sf::Vector2f(v / l) : sf::Vector2f(1.f, 0.f);
}

// ── 职能 → 模式（关卡固定分工）──
//   Flag/Core=主力战斗线 → Orbit；Screen=屏护 → Orbit；Support=支援/导弹 → Flythrough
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
        p.intent = intentForRole(states[i].role);

        FleetOrder o;
        o.targetId    = 0;              // 玩家（当前未使用）
        o.orbitDir    = p.orbitDir;
        o.weaponsFree = true;

        sf::Vector2f toPlayer = world.playerPos - states[i].centroid;
        const float  dist = std::sqrt(toPlayer.x * toPlayer.x + toPlayer.y * toPlayer.y);
        const sf::Vector2f dir = norm(toPlayer);

        if (p.intent == FleetIntent::Orbit) {
            // 定距环绕：锚点绕玩家公转，给向心前导；推力=向心 → 船头自然对敌。
            // 角速度由期望向心加速度反推：ω=√(a_c/R)，油耗 ∝ a_c。
            const float omega = std::sqrt(kOrbitAccel / kOrbitRadius);
            p.theta += omega * p.orbitDir * dt;
            const float c = std::cos(p.theta), s = std::sin(p.theta);
            o.anchor    = world.playerPos + kOrbitRadius * sf::Vector2f(c, s);
            o.anchorVel = world.playerVel
                        + kOrbitRadius * omega * p.orbitDir * sf::Vector2f(-s, c);
            o.anchorAccel = (world.playerPos - o.anchor) * (omega * omega);
            o.facing    = norm(world.playerPos - o.anchor);
            o.standoff  = kOrbitRadius;

        } else {
            // Flythrough / 导弹突击：锁定航向直线飞过；突击段丢弹；越过反向减速，停稳重置。
            const sf::Vector2f relV = states[i].meanVelocity - world.playerVel;
            const bool separating = (toPlayer.x * (world.playerVel.x - states[i].meanVelocity.x)
                                   + toPlayer.y * (world.playerVel.y - states[i].meanVelocity.y)) > 0.f;

            o.anchor      = states[i].centroid;
            o.anchorAccel = sf::Vector2f(0.f, 0.f);

            if (p.ftPast) {
                // 脱离：目标速度=玩家速度（反向加速减速）；停稳后重置下一波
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
                // 突击：进入时锁定航向 = 瞄准玩家 + 横向偏移一个 miss 距离
                if (!p.ftRunInit) {
                    const sf::Vector2f perp(-dir.y, dir.x);
                    const sf::Vector2f aimPoint = world.playerPos + perp * (kFlyPassOffset * p.passSide);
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
            o.standoff = kFlyPassOffset;
        }

        out[i] = o;
    }
}
