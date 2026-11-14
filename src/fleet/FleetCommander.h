#pragma once
#include "FleetTypes.h"
#include <vector>

// ============================================================
// FleetCommander — 抽象决策者（统一下令）
// ============================================================

class FleetCommander {
public:
    virtual ~FleetCommander() = default;

    virtual void issueOrders(const std::vector<FleetState>& states,
                             const FleetWorld& world,
                             float dt,
                             std::vector<FleetOrder>& out) = 0;
};
