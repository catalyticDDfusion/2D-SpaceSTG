#pragma once
#include <SFML/Graphics.hpp>

// ============================================================
// LevelEndLayout — 关卡结算卡布局（2026-10 单色重做）
// ============================================================
namespace LevelEndLayout {

constexpr float CARD_W_MAX     = 900.f;
constexpr float CARD_H_MAX     = 560.f;
constexpr float CARD_MARGIN_X  = 100.f;
constexpr float CARD_MARGIN_Y  = 90.f;
constexpr float CARD_PAD       = 46.f;

constexpr unsigned TITLE_SIZE  = 46;
constexpr unsigned TIME_SIZE   = 16;
constexpr unsigned LABEL_SIZE  = 10;
constexpr unsigned COL_SIZE    = 11;
constexpr unsigned ROW_SIZE    = 16;

constexpr float TITLE_DY       = 66.f;    // 标题中心距卡片上缘
constexpr float TIME_DY        = 70.f;    // 用时中心
constexpr float RULE_DY        = 108.f;   // 标题下第一条发丝线
constexpr float COL_DY         = 150.f;   // 两列标题
constexpr float ROW0_DY        = 200.f;   // 首行数据
constexpr float ROW_H          = 40.f;    // 行距
constexpr float MENU_DY        = 486.f;   // 返回菜单行（相对卡片上缘）
constexpr float MENU_ROW_H     = 54.f;

constexpr float INTRO_SECONDS  = 0.42f;
constexpr float INTRO_SLIDE_PX = 26.f;

} // namespace LevelEndLayout
