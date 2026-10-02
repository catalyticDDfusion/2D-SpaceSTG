#pragma once
#include <SFML/Graphics.hpp>

// ============================================================
// LevelSelectLayout — 关卡选择页专属布局 / 配色（右侧简报）
// ============================================================
// 只服务 LevelSelectPage 的右侧简报块。
//   转盘常量 → RadialMenuLayout.h
//   背景压暗 → CommonLayout.h
// ============================================================
namespace LevelSelectLayout {

// ── 简报位置（按窗口尺寸比例定位，随窗口缩放）──
constexpr float BRIEF_X_FRAC   = 0.60f;  // 简报 x = 窗口宽 × 此值
constexpr float BRIEF_Y_FRAC   = 0.32f;  // 简报标题 y = 窗口高 × 此值
constexpr float BRIEF_BODY_GAP = 60.f;   // 正文相对标题的 y 间距

// ── 配色 ──（★ 非游戏内界面：文字一律纯白，只靠 alpha 分主次）
inline const sf::Color BRIEF_TITLE(255, 255, 255, 255); // 关卡名
inline const sf::Color BRIEF_BODY(255, 255, 255, 230);  // 简报正文

} // namespace LevelSelectLayout
