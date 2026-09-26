#pragma once
#include "FleetCommander.h"
#include <random>
#include <vector>

// ============================================================
// EnemyFleetCommander — 敌方决策者（统一下令）
// ============================================================
// 当前策略（v1，占位）：
//   开局为每支舰队【随机】选一种攻击模式（Orbit / Flythrough）+ 随机参数，
//   开局后模式固定，逐帧把锚点轨迹写进 FleetOrder。
//   ★ 后续替换为"指挥官评估"（相对射程/加速度/强度 → 模式与 standoff），
//     替换点即 randomize()。
// ============================================================

class EnemyFleetCommander : public FleetCommander {
public:
    EnemyFleetCommander();

    void issueOrders(const std::vector<FleetState>& states,
                     const FleetWorld& world, float dt,
                     std::vector<FleetOrder>& out) override;

private:
    // 每支舰队的运行时计划（跨帧持久，按舰队下标存放）。
    struct Plan {
        FleetIntent  intent = FleetIntent::Orbit;

        // Orbit
        float orbitRadius = 1200.f;   // 环绕半径 (m)
        float orbitOmega  = 0.15f;    // 环绕角速度 (rad/s)
        float orbitDir    = 1.f;      // +1 / -1
        float theta       = 0.f;      // 当前环绕角

        // Flythrough
        sf::Vector2f ftDir{1.f, 0.f};
        float        ftS     = 0.f;   // 沿 ftDir 相对玩家的坐标（从 +range → −range 穿越）
        float        ftSpeed = 250.f;

        bool init = false;
    };

    void randomize(Plan& p);
    void randomizeFlythroughDir(Plan& p);

    std::vector<Plan> m_plans;
    std::mt19937      m_rng;
};
