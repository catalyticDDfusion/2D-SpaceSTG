#pragma once
#include "FleetCommander.h"
#include <random>
#include <vector>

// ============================================================
// EnemyFleetCommander — 敌方决策者（统一下令）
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
        float orbitDir = 1.f;      // 环绕方向 +1 / -1
        float theta    = 0.f;      // 当前环绕角

        // Flythrough
        sf::Vector2f ftRunDir{1.f, 0.f};  // 突击航向（进入突击时锁定）
        bool         ftRunInit = false;   // 本波是否已锁定航向
        bool         ftPast    = false;   // 是否已越过玩家（转脱离减速）
        float        passSide  = 1.f;     // 偏移飞掠方向 ±1
    };

    void randomize(Plan& p);

    std::vector<Plan> m_plans;
    std::mt19937      m_rng;
};
