#pragma once

// ============================================================
// ui:: — UI 层共用小工具（纯曲线，无状态、不碰物理）
// ============================================================
// 只放"多处重复的纯函数"；单处使用的工具仍留在各自 .cpp 的匿名 namespace。
// ============================================================
namespace ui {

inline float easeOutCubic(float t) {
    const float c = (t < 0.f) ? 0.f : ((t > 1.f) ? 1.f : t);
    const float inv = 1.f - c;
    return 1.f - inv * inv * inv;
}

} // namespace ui
