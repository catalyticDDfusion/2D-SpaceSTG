#pragma once
#include <SFML/Graphics.hpp>

// ============================================================
// MainMenuLayout — 主菜单专属布局常量
// ============================================================
namespace MainMenuLayout {

constexpr float BRAND_X      = 88.f;    // 品牌左缘
constexpr float BRAND_Y_FRAC = 0.115f;  // “SPACE STG” 基线中心 y = 窗口高 × 此值
constexpr float BRAND_SIZE   = 82;
constexpr float SUB_DY       = 66.f;    // 副标题相对品牌中心的下移
constexpr float RULE_DY      = 94.f;    // 发丝线相对品牌中心的下移
constexpr float RULE_W       = 386.f;

constexpr float MENU_X_FRAC  = 0.052f;  // 菜单左缘 = 窗口宽 × 此值（至少 BRAND_X）
constexpr float MENU_Y_FRAC  = 0.315f;  // 菜单首行中心 y = 窗口高 × 此值
constexpr float MENU_W_FRAC  = 0.30f;   // 菜单行宽 = 窗口宽 × 此值
constexpr float MENU_W_MIN   = 380.f;
constexpr float MENU_W_MAX   = 480.f;
constexpr float ROW_H_FRAC   = 0.064f;  // 行高 = 窗口高 × 此值
constexpr float ROW_H_MIN    = 56.f;
constexpr float ROW_H_MAX    = 70.f;
constexpr float MENU_LABEL_DY = -46.f;  // “MAIN MENU” 小标相对首行中心的上移

constexpr float SHIP_CX_FRAC  = 0.745f;  // 转台中心 x
constexpr float SHIP_CY_FRAC  = 0.50f;   // 转台中心 y
constexpr float SHIP_HEADING_DEG = -45.f; // 固定朝向：右上角 45°
constexpr float PREVIEW_DIAGONAL_PX = 580.f; // 预览舰船对角线的目标屏幕尺寸
constexpr float PREVIEW_MIN_PX_PER_M = 1.5f;
constexpr float PREVIEW_MAX_PX_PER_M = 22.f;
constexpr float SHIP_LABEL_DY = 306.f;   // 舰名相对预览中心的下移

constexpr float HINT_DY       = 46.f;    // 底部操作提示距窗口下缘

} // namespace MainMenuLayout
