#pragma once
#include <SFML/Graphics.hpp>

// ============================================================
// PauseLayout — 暂停界面布局常量（全屏发灰 + 角落 45° 斜切）
// ============================================================
// 斜切：把角落沿 45° 切掉，切面填成一块楔形（不是细带）。
// 斜向说明（SFML y 轴向下，正角度 = 顺时针）：
//   -45° = "/"（左下→右上）   右下角用这个
//   +45° = "\"（左上→右下）   左下角用这个
// ============================================================
namespace PauseLayout {

// ── 全屏发灰 ──
// ── 全屏发灰（暂停 / 结算共用；alpha 越小越透）──
inline const sf::Color OVERLAY(58, 62, 70, 60);

// ── 角落 / 斜向 ──
constexpr bool CORNER_RIGHT = true;       // true = 右下角, false = 左下角
constexpr float BAND_ANGLE_RIGHT = -45.f; // 右下角 "/"
constexpr float BAND_ANGLE_LEFT = 45.f;   // 左下角 "\"
constexpr float CORNER_MARGIN = 0.f;      // 角点内缩（0 = 正好贴角）

// ── 斜切楔形（沿两条屏幕边的长度；越大切得越大）──
constexpr float CUT_SIZE = 680.f;   // 切掉的边长
constexpr float LAYER_INSET = 54.f; // 内层比外层小多少（形成分层描边）

inline const sf::Color WEDGE_OUTER(44, 48, 55, 235); // 外层（描边色）
inline const sf::Color WEDGE_INNER(70, 75, 84, 235); // 内层（主体）

// ── 选项：沿斜切边平行、向内偏移，保证落在"宽"的部分 ──
constexpr float ITEM_INSET = 100.f;   // 距切边的垂直内移
constexpr float ITEM_T_START = 0.38f; // 沿切边位置（0/1 = 两端, 0.5 = 中点）
constexpr float ITEM_T_END = 0.62f;
constexpr float ITEM_HIT_R = 120.f; // 悬停命中半径
constexpr unsigned ITEM_SIZE = 34;

inline const sf::Color ITEM_NORMAL(190, 196, 208, 220); // 未选中
inline const sf::Color ITEM_HL(255, 255, 255, 255);     // 选中

} // namespace PauseLayout
