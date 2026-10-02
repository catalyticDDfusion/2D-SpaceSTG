#pragma once
#include <SFML/Graphics.hpp>
#include <cstddef>
#include "../../core/Palette.h"   // 色值真源

// ChartLayout — 时序图（折线/份额）的几何与配色
namespace ChartLayout {

// ── 图框 ──
constexpr float BOX_W = 340.f;   // 图框宽
constexpr float BOX_H = 56.f;    // 图框高
constexpr float BOX_PAD = 3.f;   // 图框内边距（绘图区 = BOX_W-2PAD × BOX_H-2PAD）

// ── 采样 ──
// ★ X 轴是【采样点数】不是秒：窗口时长 = POINTS × SAMPLE_EVERY ÷ 实际帧率。
constexpr int SAMPLE_EVERY = 4;        // 每 N 帧采一点
constexpr std::size_t POINTS = 150;    // 每系列点数

// ── 自动量程 ──
constexpr float MIN_SPAN_REL = 1e-3f;  // 最小跨度（相对数据中值）：防静止时把抖动放大成噪声
constexpr float MIN_SPAN_ABS = 1e-6f;  // 最小跨度的绝对兜底（全零信号）
constexpr float RANGE_SHRINK = 0.5f;   // 收紧阈值：新档跨度 < 当前 × 本值 才换（滞回）
constexpr float TARGET_DIV = 4.f;      // 目标分段数：定 nice 步长的粒度

// ── 图框右外侧刻度（只标上下限，数值看下方图例）──
constexpr float SCALE_LABEL_DX = 8.f;   // 数字距图框右缘
constexpr float SCALE_LABEL_INSET = 7.f;// 数字中心相对框上/下缘的内缩（免得上半截悬空）
constexpr unsigned SCALE_FONT = 13;
inline const sf::Color SCALE_TEXT = Palette::alpha(Palette::LIGHT_BLUE_GRAY, Palette::A_LABEL);

// ── 图例（图框下方：色块 + 名称 + 当前值；默认逐行竖排，可改横排）──
constexpr float LEGEND_GAP = 4.f;        // 图框下缘到图例首行的间距
constexpr float LEGEND_ROW_H = 18.f;     // 行高（必须 ≥ 字号，否则上下行挤在一起）
constexpr unsigned LEGEND_FONT = 15;     // 图例字号
constexpr float LEGEND_SWATCH = 7.f;     // 色块边长
constexpr float LEGEND_SWATCH_GAP = 6.f; // 色块与名称间距
constexpr float LEGEND_VALUE_DX = 8.f;   // 名称与当前值的间距
constexpr float LEGEND_ITEM_GAP = 12.f;  // 【横排】时相邻条目（色块+名+值）之间的间距
inline const sf::Color LEGEND_TEXT = Palette::alpha(Palette::LIGHT_BLUE_GRAY, Palette::A_LABEL);

inline const sf::Color FRAME = Palette::alpha(Palette::LIGHT_BLUE_GRAY, Palette::A_TRACE);   // 图框描边

} // namespace ChartLayout
