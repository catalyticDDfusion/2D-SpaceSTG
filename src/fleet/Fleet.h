#pragma once
#include "FleetTypes.h"
#include "../world/Nagv.h"      // Station
#include <vector>

// ============================================================
// Fleet — 一支平铺舰队
// ============================================================

class Fleet {
public:
    Fleet(int id, FleetRole role);

    int       id()   const { return m_id; }
    FleetRole role() const { return m_role; }

    void setRole(FleetRole role) { m_role = role; }

    void addMember(int enemyIndex) { m_members.push_back(enemyIndex); }
    const std::vector<int>& members() const { return m_members; }

    // 维护：剔除"死亡/不能机动(detach)"的成员。info 按 enemies 下标索引。
    void prune(const std::vector<FleetMemberInfo>& info);

    void setOrder(const FleetOrder& order) { m_order = order; }
    const FleetOrder& order() const { return m_order; }

    void updateStations();
    const Station* stationOf(int enemyIndex) const;

private:
    int              m_id;
    FleetRole        m_role;
    std::vector<int>     m_members;    // members: enemies 列表下标（整局稳定）
    std::vector<Station> m_stations;   // 与 m_members 对齐
    FleetOrder           m_order;      // 本帧命令（默认 Hold）
};
