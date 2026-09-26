#pragma once
#include "FleetCommander.h"
#include <random>
#include <vector>

// ============================================================
// EnemyFleetCommander — 敌方决策者（统一下令）
// ============================================================
// 太空里"同航"= 速度匹配，需要持续推力修正 → 会横船/倒推/鬼畜（物理本质，非调参）。
// 因此战斗线用【定距环绕】代替同航：保持射程 + 切向横向速度 + 向心推力（船头自然对敌）。
//
// 模式（按职能固定）：
//   Orbit      = 主力战斗线：定距环绕（半径=对炮距离），向心前导。
//   Flythrough = 支援/导弹突击：锁定航向直线飞过，突击段丢弹，越过反向减速，循环。
//
// ★ 统一模型：anchorVel = 玩家速度 + 期望相对速度。各模式只是不同的"相对速度策略"。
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

        bool init = false;
    };

    void randomize(Plan& p);

    std::vector<Plan> m_plans;
    std::mt19937      m_rng;
};
