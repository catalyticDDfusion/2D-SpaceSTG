#pragma once
#include <SFML/Graphics.hpp>

// ============================================================
// MainMenuLayout — 主菜单专属布局常量（2026-10 单色重做）
// ============================================================
// 左侧 = 品牌 + 垂直索引菜单；右侧 = 舰船预览转台。
// 竖屏比例只影响版心高度，横向仍是「左菜单 / 右转台」两栏。
// ============================================================
namespace MainMenuLayout {

// ── 品牌区（左上）──
constexpr float BRAND_X      = 88.f;    // 品牌左缘
constexpr float BRAND_Y_FRAC = 0.115f;  // “SPACE STG” 基线中心 y = 窗口高 × 此值
constexpr float BRAND_SIZE   = 82;      // 品牌字号
constexpr float SUB_DY       = 66.f;    // 副标题相对品牌中心的下移
constexpr float RULE_DY      = 94.f;    // 发丝线相对品牌中心的下移
constexpr float RULE_W       = 386.f;   // 发丝线长度

// ── 菜单（左侧）──
constexpr float MENU_X_FRAC  = 0.052f;  // 菜单左缘 = 窗口宽 × 此值（至少 BRAND_X）
constexpr float MENU_Y_FRAC  = 0.315f;  // 菜单首行中心 y = 窗口高 × 此值
constexpr float MENU_W_FRAC  = 0.30f;   // 菜单行宽 = 窗口宽 × 此值
constexpr float MENU_W_MIN   = 380.f;
constexpr float MENU_W_MAX   = 480.f;
constexpr float ROW_H_FRAC   = 0.064f;  // 行高 = 窗口高 × 此值
constexpr float ROW_H_MIN    = 56.f;
constexpr float ROW_H_MAX    = 70.f;
constexpr float MENU_LABEL_DY = -46.f;  // “MAIN MENU” 小标相对首行中心的上移

// ── 右侧舰船预览转台 ──
constexpr float SHIP_CX_FRAC  = 0.745f;  // 转台中心 x
constexpr float SHIP_CY_FRAC  = 0.50f;   // 转台中心 y
constexpr float SHIP_SPIN_DPS = 7.0f;    // 自转（度/秒）
constexpr float RETICLE_R     = 246.f;   // 内圈半径
constexpr float RETICLE_R2    = 278.f;   // 外圈半径（更淡）
constexpr float TICK_LEN      = 9.f;     // 圆周刻度长度
constexpr float GLOW_R        = 330.f;   // 舰船背光半径
constexpr float SHIP_LABEL_DY = 306.f;   // 舰名相对转台中心的下移
constexpr float SHIP_META_DY  = 332.f;   // 副标（RANDOM HULL…）再下移

// ── 页面分隔 ──
constexpr float HINT_DY       = 46.f;    // 底部操作提示距窗口下缘

} // namespace MainMenuLayout
