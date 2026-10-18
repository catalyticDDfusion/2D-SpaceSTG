#pragma once
#include <SFML/Graphics.hpp>

// ============================================================
// BriefingLayout — 出击页专属排版（2026-10 单色重做）
// ============================================================
// 浮层：全屏压暗 + 居中任务卡（标题 / 简报正文 / Back / Continue）。
// 配色全部引用 UiTheme / Palette，本文件只放几何与字号。
// ============================================================
namespace BriefingLayout {

constexpr float CARD_W_MAX     = 820.f;   // 卡片最大宽
constexpr float CARD_H_MAX     = 520.f;   // 卡片最大高
constexpr float CARD_MARGIN_X  = 120.f;   // 卡片距窗口左右的最小边距
constexpr float CARD_MARGIN_Y  = 100.f;   // 卡片距窗口上下的最小边距
constexpr float CARD_PAD       = 44.f;    // 卡片内边距
constexpr float CARD_RULE_DY   = 132.f;   // 标题下的发丝线（相对卡片上缘）
constexpr unsigned TITLE_SIZE  = 46;      // 关卡名
constexpr unsigned LABEL_SIZE  = 10;      // “MISSION BRIEFING”
constexpr unsigned BODY_SIZE   = 18;      // 简报正文
constexpr float BODY_DY        = 172.f;   // 正文相对卡片上缘
constexpr float SECTION_DY     = 34.f;    // 小标相对卡片上缘

constexpr float BTN_W          = 168.f;   // 底部按钮宽
constexpr float BTN_H          = 44.f;    // 底部按钮高
constexpr float BTN_BOTTOM_PAD = 34.f;    // 按钮距卡片下缘

} // namespace BriefingLayout
