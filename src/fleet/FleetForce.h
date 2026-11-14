#pragma once
#include "Fleet.h"
#include "FleetCommander.h"
#include <memory>
#include <vector>

// ============================================================
// FleetForce — 一个阵营的全部舰队（平铺）+ 可选决策者
// ============================================================

class FleetForce {
public:
    void clear();

    Fleet& addFleet(int id, FleetRole role);

    Fleet* findFleet(int id);

    std::vector<Fleet>&       fleets()       { return m_fleets; }
    const std::vector<Fleet>& fleets() const { return m_fleets; }

    void setCommander(std::unique_ptr<FleetCommander> commander);

    void update(const std::vector<FleetMemberInfo>& members,
                const FleetWorld& world, float dt);

    const Station* stationOf(int enemyIndex) const;

private:
    void updateRoles(float dt);

    std::vector<Fleet>              m_fleets;
    std::unique_ptr<FleetCommander> m_commander;      // 可空：无决策者 → 不解算阵位

    std::vector<Station> m_stationTable;   // 按 enemies 下标索引的阵位查表
    std::vector<char>    m_hasStation;     // 对应位是否有阵位
};
