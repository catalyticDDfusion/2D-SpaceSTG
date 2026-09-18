#pragma once
#include "LevelDef.h"
#include "../contract/TelemetrySnapshot.h"
#include <vector>
#include <cstddef>

// ============================================================
// LevelDirector — 关卡推进器（每帧）
// ============================================================
// 两条轨【并行】跑，任一结束即关卡结束（OR 语义，先到先算）：
//
//   track 1 = steps    有序教学步骤。每帧【全查所有步】并锁存 —— 玩家抢跑
//                      做的动作照样记账，显示指针推到那步时瞬间通过。
//                      （只查当前步的话，抢跑就白做，教程会卡住。）
//                      该轨走完 = 结束。
//   track 2 = endConds 每帧重算，任一成立即结束（不锁存）。
//
// ★ 空区间陷阱：steps 为空时不算"走完"（all_of(空) 恒真，
//   会把无步骤的关卡一进就结束）。endConds 为空则天然不参与。
// ★ 运行状态全部存在本对象里，绝不写回 LevelDef ——
//   allLevels() 返回进程级 static 表，写进去会在重开关卡时残留。
// ============================================================

namespace Levels {

class LevelDirector {
public:
    // 绑定关卡并清空运行状态（initWorld 时调用）。
    // level 须比本对象活得久（关卡表是进程级 static，满足）。
    void reset(const LevelDef& level);

    // 每帧推进。返回 true 表示【本帧刚刚结束】—— 之后恒 false，避免重复触发。
    bool update(const TelemetrySnapshot& snap);

    bool finished() const { return m_finished; }

    // 当前显示中的步骤；全部完成或该关无步骤时返回 nullptr。
    const Condition* currentStep() const;

private:
    const LevelDef*   m_level = nullptr;
    std::vector<char> m_stepDone;          // 每步的锁存标志，下标对应 m_level->steps
    std::size_t       m_stepIndex = 0;     // 显示推进指针
    bool              m_finished  = false;
};

}  // namespace Levels
