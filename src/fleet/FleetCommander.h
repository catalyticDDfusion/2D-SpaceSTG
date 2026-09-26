#pragma once
#include "FleetTypes.h"
#include <vector>

// ============================================================
// FleetCommander — 抽象决策者（统一下令）
// ============================================================
// 一个阵营一个决策者：一次为【所有】舰队各产出一条 FleetOrder。
// 具体实现见 EnemyFleetCommander（敌方）；玩家侧将来可换脚本/人工实现。
//
// ★ out 按【下标】与 states 对齐：out[i] 属于 states[i]。调用方保证 out.size()==states.size()。
// ============================================================

class FleetCommander {
public:
    virtual ~FleetCommander() = default;

    virtual void issueOrders(const std::vector<FleetState>& states,
                             const FleetWorld& world,
                             float dt,
                             std::vector<FleetOrder>& out) = 0;
};
