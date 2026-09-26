#pragma once
#include "FleetCommander.h"
#include <random>
#include <vector>

// ============================================================
// EnemyFleetCommander — 敌方决策者（统一下令）
// ============================================================
// 开局为每支舰队随机选一种攻击模式 + 参数，逐帧把锚点轨迹写进 FleetOrder：
//
//   Orbit（环绕）：锚点绕玩家圆周运动；给【向心加速度 ω²R】当前导，
//                  由引擎持续提供向心力（PD 只补误差）。
//
//   Flythrough（飞掠 / 一次攻击波）：锚点沿"舰队→玩家"连线穿越，速度按距离分段：
//     · 安全距离外（s > -danger）: 巡航速度 kFlyCruiseSpeed → 舰加速/保持
//     · 危险区 |s| ≤ danger      : 仍巡航 → 舰速度与锚点一致 → PD 误差≈0
//                                  ⇒ 自然【滑行】且船头对敌（迎弹）
//     · 脱离危险区（s < -danger）: 目标速度 0 → 舰【反向加速】减速
//     减速离远后重置：换方向再冲一波。
//
// ★ 决策律是占位；后续替换为"指挥官评估"（相对射程/加速度/强度 → 模式与 standoff）。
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
        sf::Vector2f ftDir{1.f, 0.f}; // 穿越方向（从舰队指向玩家；舰沿 -ftDir 前进）
        float ftS     = 0.f;          // 相对玩家的有向坐标（+ = 尚未到达，− = 已越过）(m)

        // Parallel（同航战）
        sf::Vector2f parallelOffset{0.f, 0.f};  // 相对玩家的舷侧站位（世界系固定偏移）
        bool         parallelInThreat = false;  // 是否已在"威胁距离"内（迟滞用）

        bool init = false;
    };

    void randomize(Plan& p, sf::Vector2f fleetCentroid, sf::Vector2f playerPos);
    void newFlythroughRun(Plan& p, sf::Vector2f playerPos, sf::Vector2f fleetCentroid);

    std::vector<Plan> m_plans;
    std::mt19937      m_rng;
};
