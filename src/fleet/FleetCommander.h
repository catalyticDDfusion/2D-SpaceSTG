#pragma once
#include "Fleet.h"
#include <vector>

// ============================================================
// FleetCommander — 抽象决策者（统一下令）
// ============================================================
// 一个阵营一个决策者：一次为【所有】舰队各产出一条 FleetOrder。
// 具体实现（AI / 脚本 / 未来己方指挥）留待决策律确定后编写；本文件只定接口。
//
// ★ 返回列表按【下标】与传入 fleets 对齐：orders[i] 属于 fleets[i]。
//   返回长度不足的尾部舰队保持原命令；多余的忽略。
// ★ 当前签名只接"舰队列表 + dt"；当决策律需要世界信息（玩家/战场）时再扩展签名。
// ============================================================

class FleetCommander {
public:
    virtual ~FleetCommander() = default;

    virtual std::vector<FleetOrder> issueOrders(const std::vector<Fleet>& fleets,
                                                float dt) = 0;
};
