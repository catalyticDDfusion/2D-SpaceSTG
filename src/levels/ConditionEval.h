#pragma once
#include "LevelDef.h"
#include "../contract/TelemetrySnapshot.h"

// ============================================================
// ConditionEval — 关卡条件判定
// ============================================================
//
// ★ 纯函数、无状态 —— 本文件不持有任何"曾经成立"的记忆。
//   锁存（做过一次即永久成立）由调用方按轨决定：
//   track 1 锁存，track 2 不锁存。
// ★ 未实现的 CondType 返回 false（不报错、不打断推进）—— 按需增补。
// ============================================================

namespace Levels {

// 反应堆"启动完成"的压强阈值 (MPa)。
constexpr float kReactorStartPressure_MPa = 95.f;

bool evalCondition(const Condition& c, const TelemetrySnapshot& snap);

}  // namespace Levels
