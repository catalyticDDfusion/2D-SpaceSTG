#pragma once
#include <SFML/System/Vector2.hpp>
#include <cmath>
#include "core/Constants.h"   // Const::PI

// ============================================================
// ui:: — UI 层共用小工具（纯几何 / 曲线，无状态、不碰物理）
// ============================================================
// 此前 dirDeg 在 PausePage / RadialMenu / ReactorTelegraph 各写一份，
// easeOutCubic 在 PausePage / LevelEndPanel 各写一份 —— 统一到这里。
// 只放"多处重复的纯函数"；单处使用的工具仍留在各自 .cpp 的匿名 namespace。
// ============================================================
namespace ui {

// 单位方向向量：角度(度, 屏幕系 x 向右 / y 向下) → {cos, sin}
// 用于放射转盘、车钟扇弧、斜切飞入方向等所有"角度 → 方向"的地方。
inline sf::Vector2f dirDeg(float deg) {
    const float r = deg * Const::PI / 180.f;
    return {std::cos(r), std::sin(r)};
}

// 缓出曲线（easeOutCubic）：起步快、收尾稳。t ∈ [0,1] → [0,1]（越界自动夹断）
// 各页面的飞入/飞出动画统一用它，保证手感一致。
inline float easeOutCubic(float t) {
    const float c = (t < 0.f) ? 0.f : ((t > 1.f) ? 1.f : t);
    const float inv = 1.f - c;
    return 1.f - inv * inv * inv;
}

} // namespace ui
