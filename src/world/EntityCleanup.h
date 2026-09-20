#pragma once
#include "BattleWorld.h"

// ============================================================
// entityCleanup — 物理阶段末回收（渲染前）
// ============================================================
// 本项目唯一的"手写 GC"：四个容器各有各的回收规则，且步骤之间靠指针关系串成
// 一条不能重排的链（逐条理由见 .cpp 函数头）。
//
// ★ 为什么是自由函数而不是类：它零状态 —— 输入只有 world，输出就是 world 自己的
//   变化。无状态的步骤在本项目都是这个形状（solidImpact::run /
//   exhaust::applyArmorDamage / resolveShipShipCollisions）。
//
// ★ 调用时机写在调用点，因为从这个签名读不出来：
//   位于【物理之后、render 之前、关卡判定与遥测之前】—— 判定读到的存活数必须是本帧最终值，
//   且在 render 之前回收，死物不会多画一帧。

namespace entityCleanup {

void run(BattleWorld& world);

}  // namespace entityCleanup
