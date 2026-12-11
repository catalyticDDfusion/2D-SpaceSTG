#pragma once
#include <cstddef>
#include "../contract/TelemetrySnapshot.h"

// ============================================================
// ui:: — UI 层共用小工具（纯函数，无状态、不碰物理）
// ============================================================
// 只放"多处重复的纯函数"；单处使用的工具仍留在各自 .cpp 的匿名 namespace。
// ============================================================
namespace ui {

inline float easeOutCubic(float t) {
    const float c = (t < 0.f) ? 0.f : ((t > 1.f) ? 1.f : t);
    const float inv = 1.f - c;
    return 1.f - inv * inv * inv;
}

// 百分比：向上取整并夹在 0..100。
// ★ HUD 弹药读数与准心读数共用此口径，同一个数值在两处不会显示成两个百分比。
inline int percentCeil(int value, int total) {
    if (total <= 0 || value <= 0) return 0;
    const int pct = (value * 100 + total - 1) / total;
    return (pct > 100) ? 100 : pct;
}

// 首门主炮的当前槽（currentSlot 越界 → 回退到 0 槽）；无主炮 / 无槽 → nullptr。
// ★ 主炮多门时 HUD 与准心都只显示第一门（切槽命令本身作用于全部主炮）。
inline const TelemetrySnapshot::SlotStatus* firstMainGunSlot(const TelemetrySnapshot& snap) {
    if (snap.mainGuns.empty()) return nullptr;
    const TelemetrySnapshot::TurretStatus& t = snap.mainGuns.front();
    if (t.slots.empty()) return nullptr;
    int idx = t.currentSlot;
    if (idx < 0 || idx >= static_cast<int>(t.slots.size())) idx = 0;
    return &t.slots[static_cast<std::size_t>(idx)];
}

}  // namespace ui
