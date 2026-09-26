#pragma once
#include "Fleet.h"
#include "FleetCommander.h"
#include <memory>
#include <vector>

// ============================================================
// FleetForce — 一个阵营的全部舰队（平铺）+ 可选决策者
// ============================================================
// 职责：持有舰队集合；每帧维护（剔除死亡/detach 瘫痪）、聚合 FleetState、
//       驱动决策者统一下令、把命令解算成逐舰阵位。
//
// 本类不认"敌/己"，也不持有实体容器 —— 上层（PlayingState）每帧把成员信息喂进来
// （方案 A：依赖写在签名上）。必须为"己方舰队"预留：同一套可用于玩家侧。
// ============================================================

class FleetForce {
public:
    // 清空舰队集合（决策者保留）。世界重建时调用。
    void clear();

    // 装配一支舰队（关卡编组用）。返回引用便于追加成员。
    Fleet& addFleet(int id, FleetRole role);

    // 按 id 查找；找不到返回 nullptr。
    Fleet* findFleet(int id);

    std::vector<Fleet>&       fleets()       { return m_fleets; }
    const std::vector<Fleet>& fleets() const { return m_fleets; }

    // 设置决策者（抽象对象）。传 nullptr 表示暂无决策者（不解算阵位）。
    void setCommander(std::unique_ptr<FleetCommander> commander);

    // 每帧推进。members 按 enemies 下标索引（与舰队成员下标一致）。
    void update(const std::vector<FleetMemberInfo>& members,
                const FleetWorld& world, float dt);

    // 按 enemies 下标取阵位；不属于任何舰队 / 无决策者 → nullptr。
    const Station* stationOf(int enemyIndex) const;

private:
    // 职能变更 seam：规则待定，当前空实现（调用点已在 update 内）。
    void updateRoles(float dt);

    std::vector<Fleet>              m_fleets;
    std::unique_ptr<FleetCommander> m_commander;      // 可空：无决策者 → 不解算阵位

    std::vector<Station> m_stationTable;   // 按 enemies 下标索引的阵位查表
    std::vector<char>    m_hasStation;     // 对应位是否有阵位
};
