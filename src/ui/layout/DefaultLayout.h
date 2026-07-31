#pragma once
#include <SFML/Graphics.hpp>

// ============================================================
// DefaultLayout — 布局常量
// ============================================================
// 集中管理 HUD 中所有元素的屏幕坐标。
// 改布局只需编辑此文件，不碰逻辑代码。
// ============================================================

namespace HUDLayout {

    // ── 左上角：状态读数 ──
    constexpr float LEFT_READOUT_X  = 10.f;
    constexpr float LEFT_READOUT_Y0 = 10.f;
    constexpr float LEFT_READOUT_DY = 20.f;   // 行高

    // ── 左下角：滑条组 ──
    constexpr float SLIDER_BASE_X = 60.f;
    constexpr float SLIDER_BASE_Y = 960.f;
    constexpr float SLIDER_GAP    = 80.f;
    constexpr int   SLIDER_COUNT  = 5;

    // ── 右上角：反应堆状态 ──
    constexpr float RIGHT_PANEL_X  = 1000.f;
    constexpr float RIGHT_PANEL_Y0 = 10.f;
    constexpr float RIGHT_PANEL_DY = 20.f;

    // ── 右上角：反应堆按钮组 ──
    constexpr float BTN_ROW_Y = 80.f;
    constexpr float BTN_X0    = 1000.f;
    constexpr float BTN_W     = 90.f;
    constexpr float BTN_H     = 28.f;
    constexpr float BTN_GAP   = 6.f;

    // ── 字体大小 ──
    constexpr unsigned int FONT_SIZE_NORMAL = 24;
    constexpr unsigned int FONT_SIZE_LARGE  = 48;
    constexpr unsigned int FONT_SIZE_TITLE  = 64;

    // ── 左上角：FPS 显示（紧接状态读数之后）──
    constexpr float FPS_DISPLAY_X = LEFT_READOUT_X;
    constexpr float FPS_DISPLAY_Y = LEFT_READOUT_Y0 + LEFT_READOUT_DY * 7.f;

    // ── 颜色 ──
    inline const sf::Color TEXT_NORMAL(255, 255, 255, 255);
    inline const sf::Color TEXT_WARN(255, 200, 50, 255);
    inline const sf::Color TEXT_DANGER(255, 80, 80, 255);
    inline const sf::Color TEXT_OK(80, 255, 120, 255);

    // ── 按钮配色 ──
    inline const sf::Color BTN_IDLE(60, 60, 60, 200);
    inline const sf::Color BTN_START_HOVER(100, 180, 100, 220);
    inline const sf::Color BTN_START_PRESS(40, 120, 40, 240);
    inline const sf::Color BTN_COMBAT_HOVER(220, 160, 60, 220);
    inline const sf::Color BTN_COMBAT_PRESS(180, 100, 20, 240);
    inline const sf::Color BTN_DANGER_HOVER(220, 100, 100, 220);
    inline const sf::Color BTN_DANGER_PRESS(160, 40, 40, 240);

}  // namespace HUDLayout
