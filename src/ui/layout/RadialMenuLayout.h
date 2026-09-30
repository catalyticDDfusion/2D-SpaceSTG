#pragma once
#include <SFML/Graphics.hpp>
#include "CommonLayout.h"   // 跨页共用色（PLAYER_BLUE）

// ============================================================
// RadialMenuLayout — 放射式转盘菜单（主菜单）布局 / 手感常量
// ============================================================
// 从 DefaultLayout 拆出：只服务 RadialMenu，改转盘位置/半径/间距/弹簧/
// 配色只改这里，不碰 HUD 布局。
//
// ★ 半径参数化：轴心不直接给，而由【选中项屏幕 x − 半径】反推
//   （pivot.x = ITEM_X − RADIUS）。加大 RADIUS 只改变弧的曲率/长度，
//   选中项始终停在 ITEM_X，不会随半径变大而跑出屏幕。
// ============================================================
namespace RadialMenuLayout {

// ── 位置 / 半径 ──
constexpr float ITEM_X =
    540.f; // 选中项屏幕 x（轴心 x = ITEM_X − RADIUS，自动落在屏外）
constexpr float PIVOT_Y_FRAC = 0.5f; // 选中项 / 轴心 y = 窗口高 × 此比例
constexpr float RADIUS = 2400.f;     // 弧半径（越大弧越平缓、越长）
constexpr float SLOT_DEG =
    9.5f; // 相邻项角间距（度）→ 项间距 ≈ RADIUS × SLOT_DEG

// ── 手感 ──
constexpr float SPRING_K = 220.f; // 吸附弹簧刚度
constexpr float DAMP_C = 20.f;    // 阻尼（越小回弹越明显）

// ── 视觉 ──
constexpr float HL_SIGMA_DEG = 6.f; // 高亮角衰减宽度（度）
constexpr float LABEL_OUT = 70.f;   // 标签相对弧上项位置的外推距离
constexpr float CLICK_REACH = 60.f; // 鼠标点击命中半径（标签中心起算）
constexpr float SCALE_BASE = 0.85f; // 远离选中位的文字缩放
constexpr float SCALE_GAIN = 0.65f; // 选中位额外放大（选中 ≈ 1.5×）
constexpr unsigned ITEM_SIZE = 50;  // 菜单项字号

// 深灰底部：沿弧的环带（转盘"轨道"，垫在菜单项下面）
constexpr float BASE_THICKNESS = 200.f; // 环带径向厚度
constexpr float BASE_PAD_DEG = 100.f;   // 两端各外延的角度

inline const sf::Color ITEM_NORMAL = Palette::alpha(Palette::ITEM_BLUE_GRAY, Palette::A_LABEL); // 普通项
inline const sf::Color ITEM_HL     = Palette::WHITE;      // 选中项
inline const sf::Color ACCENT      = Palette::PLAYER_BLUE; // 强调 = 玩家蓝
inline const sf::Color BASE        = Palette::alpha(Palette::DARK_BASE, Palette::A_EMPH); // 深灰底部环带

} // namespace RadialMenuLayout
