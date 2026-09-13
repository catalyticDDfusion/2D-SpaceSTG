#pragma once
#include <SFML/Graphics.hpp>

// ============================================================
// MainMenuLayout — 主菜单专属布局常量（右侧随机舰船展示）
// ============================================================
// 只服务 MainMenuPage 的舰船展示元素；转盘常量在 RadialMenuLayout.h。
// ============================================================
namespace MainMenuLayout {

// ── 右侧舰船展示（无框：整窗 view，靠 view 中心/缩放把船摆到右侧）──
constexpr float SHIP_CX_FRAC  = 0.78f; // 展示中心 x = 窗口宽 × 此比例
constexpr float SHIP_CY_FRAC  = 0.50f; // 展示中心 y = 窗口高 × 此比例
constexpr float SHIP_PX_PER_M = 8.5f;  // 缩放：像素/米（越大船越大；8.5 ≈ 原 10 的 85%）
constexpr float SHIP_SPIN_DPS = 10.f;  // 自转速度（度/秒）

} // namespace MainMenuLayout
