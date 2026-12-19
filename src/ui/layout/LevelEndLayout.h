#pragma once
#include <SFML/Graphics.hpp>

// ============================================================
// LevelEndLayout — 关卡结算卡布局
// ============================================================
namespace LevelEndLayout {

constexpr float CARD_W_MAX     = 900.f;
constexpr float CARD_H_MAX     = 468.f;
constexpr float CARD_MARGIN_X  = 100.f;
constexpr float CARD_MARGIN_Y  = 64.f;
constexpr float CARD_PAD       = 48.f;

constexpr unsigned TITLE_SIZE  = 42;
constexpr unsigned TIME_SIZE   = 16;
constexpr unsigned LABEL_SIZE  = 10;
constexpr unsigned COL_SIZE    = 11;
constexpr unsigned ROW_SIZE    = 17;

constexpr float STATUS_DY      = 32.f;    // 小标中心距卡片上缘
constexpr float TITLE_DY       = 82.f;    // 标题中心
constexpr float TIME_DY        = 82.f;    // 用时中心，与标题同一基线
constexpr float RULE_DY        = 122.f;   // 标题下发丝线
constexpr float COL_DY         = 148.f;   // PLAYER / ENEMY 列标题
constexpr float COL_RULE_DY    = 168.f;   // 列标题下发丝线
constexpr float ROW0_DY        = 200.f;   // 首行数据
constexpr float ROW_H          = 40.f;    // 行距
constexpr float MENU_DY        = 386.f;   // 返回菜单行（相对卡片上缘）
constexpr float MENU_ROW_H     = 52.f;

constexpr float INTRO_SECONDS  = 0.42f;
constexpr float INTRO_SLIDE_PX = 26.f;

} // namespace LevelEndLayout
