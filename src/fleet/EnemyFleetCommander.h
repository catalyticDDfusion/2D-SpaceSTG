#pragma once
#include "FleetCommander.h"
#include <random>
#include <vector>

// ============================================================
// EnemyFleetCommander — 敌方决策者（统一下令）
// ============================================================
// 模式由职能固定决定（见 intentForRole），逐帧把锚点/速度写进 FleetOrder：
//
//   Orbit（环绕）：锚点绕玩家圆周运动；给向心加速度 ω²R 当前导。
//
//   Flythrough（飞掠）：以【巡航速度朝玩家方向】飞（速度指令，不抢跑），
//     危险区内 coast（滑行迎弹），脱离后目标速度=玩家速度（反向加速减速），
//     减速到相对静止后重置 → 再冲一波。⇒ 会真正贴近玩家飞过。
//
//   Parallel（同航战）：站位在玩家舷侧，相对速度 = 接近 + 横向（不严格为 0），
//     威胁距离内 coast（滑行迎弹）。
//
// ★ 决策律是占位；后续替换为"指挥官评估"。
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

        // Flythrough（飞掠 / 导弹突击；带弹船顺带丢弹）
        sf::Vector2f ftRunDir{1.f, 0.f};  // ★ 突击航向：进入突击时【锁定】，之后直线飞过
        bool         ftRunInit = false;   // 本波是否已锁定航向
        bool         ftPast    = false;   // 是否已越过玩家（转脱离减速）

        // Parallel
        sf::Vector2f parallelOffset{0.f, 0.f};  // 相对玩家的舷侧站位（世界系固定偏移）
        float        parallelCrossSign = 1.f;   // 横向漂移方向 ±1

        bool init = false;
    };

    void randomize(Plan& p);

    std::vector<Plan> m_plans;
    std::mt19937      m_rng;
};
