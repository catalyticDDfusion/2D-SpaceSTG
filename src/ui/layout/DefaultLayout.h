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
    constexpr float LEFT_READOUT_X  = 60.f;
    constexpr float LEFT_READOUT_Y0 = 60.f;
    constexpr float LEFT_READOUT_DY = 20.f;   // 行高

    // ── 左下角：滑条组（横向半透明血条，手动排布可微调）──
    constexpr float SLIDER_X0       = 60.f;    // 血条左上角 x
    constexpr float SLIDER_BAR_W    = 240.f;   // 血条宽
    constexpr float SLIDER_BAR_H    = 16.f;    // 血条高
    constexpr float SLIDER_ROW_GAP  = 70.f;    // 纵向堆叠行距
    // 各滑条手动位置（左下角，自上而下）
    constexpr float SLIDER_PWR_Y  = 1040.f;
    constexpr float SLIDER_AB_Y   = SLIDER_PWR_Y  - SLIDER_ROW_GAP;
    constexpr float SLIDER_ACEL_Y = SLIDER_AB_Y   - SLIDER_ROW_GAP;
    constexpr float SLIDER_H2O_Y  = SLIDER_ACEL_Y - SLIDER_ROW_GAP;
    constexpr float SLIDER_DEUT_Y = SLIDER_H2O_Y  - SLIDER_ROW_GAP;

    // ── 滑条颜色：不同 alpha 的白色 ──
    inline const sf::Color SLIDER_BACKING(255, 255, 255, 30);   // 衬底（半透明）
    inline const sf::Color SLIDER_BAR(255, 255, 255, 120);      // 血条
    inline const sf::Color SLIDER_PENDING(255, 255, 255, -10);  // 待发/目标条（在血条之上）
    inline const sf::Color SLIDER_TRI(255, 255, 255, 255);      // 指示三角

    // ── 右上角：反应堆状态 ──
    constexpr float RIGHT_PANEL_X  = 1000.f;
    constexpr float RIGHT_PANEL_Y0 = 60.f;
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

    // ── FPS 显示（右上角）──
    constexpr float FPS_DISPLAY_X = 1500.f;
    constexpr float FPS_DISPLAY_Y = 1150.f;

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
