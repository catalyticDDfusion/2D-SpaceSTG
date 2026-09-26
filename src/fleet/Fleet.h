#pragma once
#include "FleetTypes.h"
#include "../world/Nagv.h"      // Station
#include <vector>

// ============================================================
// Fleet — 一支平铺舰队
// ============================================================
// 只持有【隶属关系 + 职能 + 本帧命令 + 逐员阵位】，不做决策。
// 决策由 FleetCommander 产出，经 FleetForce 分发到这里；阵位由本类按命令解算。
//
// 成员表示：BattleWorld::enemies 是 std::list，开局后只追加不删除（死舰转残骸仍留在
// 列表中），故【下标】在整局内稳定。此处用 int 下标而非裸指针，避免指针跨帧存活。
// ★ 编组在关卡写死，开局后 m_members 只做剔除（死亡/瘫痪）；职能 m_role 运行期可变。
// ============================================================

class Fleet {
public:
    Fleet(int id, FleetRole role);

    int       id()   const { return m_id; }
    FleetRole role() const { return m_role; }

    // 职能变更入口（预留）：变更规则留待后续，当前仅提供写入口。
    void setRole(FleetRole role) { m_role = role; }

    // 编组：加入一名成员（enemies 稳定下标）。开局装配时调用。
    void addMember(int enemyIndex) { m_members.push_back(enemyIndex); }
    const std::vector<int>& members() const { return m_members; }

    // 维护：剔除"死亡/不能机动(detach)"的成员。info 按 enemies 下标索引。
    void prune(const std::vector<FleetMemberInfo>& info);

    // 本帧命令（决策者产出 → FleetForce 写入）。
    void setOrder(const FleetOrder& order) { m_order = order; }
    const FleetOrder& order() const { return m_order; }

    // 由本帧命令（锚点 + 朝向 + 职能）解算每名成员的阵位。
    void updateStations();
    // 按 enemies 下标取阵位；非本舰队成员 → nullptr。
    const Station* stationOf(int enemyIndex) const;

private:
    int              m_id;
    FleetRole        m_role;
    std::vector<int>     m_members;    // members: enemies 列表下标（整局稳定）
    std::vector<Station> m_stations;   // 与 m_members 对齐
    FleetOrder           m_order;      // 本帧命令（默认 Hold）
};
