#pragma once
#include <SFML/Graphics.hpp>
#include <cstdint>
#include "CommonLayout.h"   // 跨页共用色

// ============================================================
// TelegraphLayout — 反应堆模式列（现在嵌在左上角反应堆栏位右侧）
// ============================================================
// 结构：REACTOR MODE 小标 + 一条发丝线 + 四行右对齐档位名。
// ============================================================
namespace TelegraphLayout {

constexpr float PANEL_W      = 220.f;   // 模式列宽（左上栏位右侧）
constexpr float RIGHT_MARGIN = 60.f;
constexpr float TOP_Y        = 100.f;
constexpr float TITLE_H      = 30.f;
constexpr float ROW_H        = 40.f;
constexpr float RULE_DY      = 24.f;    // 发丝线相对小标基线

constexpr unsigned TITLE_FONT = 13;     // “REACTOR MODE”
constexpr unsigned ITEM_FONT  = 20;     // 档位名

constexpr float MARK_SIZE     = 7.f;    // 档位左侧小方块
constexpr float MARK_GAP      = 16.f;   // 方块与文字间距

inline const sf::Color TITLE      = Palette::alpha(Palette::WHITE, Palette::A_LABEL);
inline const sf::Color TEXT_IDLE  = Palette::alpha(Palette::WHITE, Palette::A_LABEL);
inline const sf::Color TEXT_HOVER = Palette::alpha(Palette::WHITE, Palette::A_EMPH);
inline const sf::Color TEXT_ACTIVE = Palette::WHITE;
inline const sf::Color MARK_ACTIVE = Palette::WHITE;
inline const sf::Color RULE       = Palette::alpha(Palette::WHITE, Palette::A_TRACE);
inline const sf::Color HOVER_BG   = Palette::alpha(Palette::WHITE, Palette::A_SURFACE);

} // namespace TelegraphLayout
