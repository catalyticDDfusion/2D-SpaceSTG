#pragma once
#include "Fleet.h"
#include "FleetCommander.h"
#include <memory>
#include <vector>

// ============================================================
// FleetForce — 一个阵营的全部舰队（平铺）+ 可选决策者
// ============================================================
// 职责：
//   1. 持有本阵营平铺的舰队集合（由关卡编组装配）。
//   2. 预留给"职能变更"的 seam（updateRoles，当前空实现）。
//   3. 驱动决策者统一下令，并把命令分发给各舰队。
//
// 本类不认"敌/己"，也不碰实体容器 —— 上层（PlayingState）负责装配与喂数据。
// 必须为"己方舰队"预留：将来同一套 FleetForce 可用于玩家侧。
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

    // 设置决策者（抽象对象）。传 nullptr 表示暂无决策者（本帧不下令）。
    void setCommander(std::unique_ptr<FleetCommander> commander);

    // 每帧推进：① 职能变更（预留）② 决策者统一下令并分发。
    void update(float dt);

private:
    // 职能变更 seam：未来在此按规则改动各舰队的 role。当前为空实现（规则待定）。
    void updateRoles(float dt);

    std::vector<Fleet>              m_fleets;
    std::unique_ptr<FleetCommander> m_commander;   // 可空：无决策者 → 不下令
};
