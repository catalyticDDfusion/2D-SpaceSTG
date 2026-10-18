#pragma once
#include <SFML/Graphics.hpp>
#include <cstdint>
#include "CommonLayout.h"   // 跨页共用色

// ============================================================
// TelegraphLayout — 反应堆车钟（Engine Order Telegraph）布局
// ============================================================
// 2026-10 重做：从"右上角扇弧"改为"右上角竖向档位表"。
//   理由：单色 UI 里细弧+旋转文字的可读性差；竖向表在任意窗口比例下都稳定，
//         也更容易与左上信息窗的排版（小标 + 发丝线）统一。
// 结构：REACTOR MODE 小标 + 一条发丝线 + 四行右对齐档位名。
// ============================================================
namespace TelegraphLayout {

constexpr float PANEL_W      = 280.f;   // 命中区宽
constexpr float RIGHT_MARGIN = 60.f;    // 右缘距窗口右缘
constexpr float TOP_Y        = 100.f;   // 小标顶部 y
constexpr float TITLE_H      = 30.f;    // 小标行高
constexpr float ROW_H        = 40.f;    // 每个档位行高
constexpr float RULE_DY      = 24.f;    // 发丝线相对小标基线

constexpr unsigned TITLE_FONT = 13;     // “REACTOR MODE”
constexpr unsigned ITEM_FONT  = 20;     // 档位名

constexpr float MARK_SIZE     = 7.f;    // 档位左侧小方块
constexpr float MARK_GAP      = 16.f;   // 方块与文字间距

// ── 配色 ──
inline const sf::Color TITLE      = Palette::alpha(Palette::WHITE, Palette::A_LABEL);
inline const sf::Color TEXT_IDLE  = Palette::alpha(Palette::WHITE, Palette::A_LABEL);
inline const sf::Color TEXT_HOVER = Palette::alpha(Palette::WHITE, Palette::A_EMPH);
inline const sf::Color TEXT_ACTIVE = Palette::WHITE;
inline const sf::Color MARK_IDLE  = Palette::alpha(Palette::WHITE, Palette::A_SURFACE);
inline const sf::Color MARK_ACTIVE = Palette::WHITE;
inline const sf::Color RULE       = Palette::alpha(Palette::WHITE, Palette::A_TRACE);
inline const sf::Color HOVER_BG   = Palette::alpha(Palette::WHITE, Palette::A_SURFACE);

} // namespace TelegraphLayout
