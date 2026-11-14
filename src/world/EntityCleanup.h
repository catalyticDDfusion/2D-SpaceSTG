#pragma once
#include "BattleWorld.h"

// ============================================================
// entityCleanup — 物理阶段末回收（渲染前）
// ============================================================
// 本项目唯一的"手写 GC"：四个容器各有各的回收规则，且步骤之间靠指针关系串成
// 一条不能重排的链。
//   位于【物理之后、render 之前、关卡判定与遥测之前】—— 判定读到的存活数必须是本帧最终值，
//   且在 render 之前回收，死物不会多画一帧。

namespace entityCleanup {

void run(BattleWorld& world);

}  // namespace entityCleanup
