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
    constexpr float LEFT_READOUT_X  = 40.f;
    constexpr float LEFT_READOUT_Y0 = 60.f;
    constexpr float LEFT_READOUT_DY = 75.f;   // 行高（滑条+标签整体堆叠间距）
    constexpr float LOGBAR_H        = 16.f;   // 对数条高度（流率/功率/压强）

    // ── 左下角：滑条组（横向半透明血条，手动排布可微调）──
    constexpr float SLIDER_X0       = 40.f;    // 血条左上角 x
    constexpr float SLIDER_BAR_W    = 240.f;   // 血条宽
    constexpr float SLIDER_BAR_H    = 16.f;    // 血条高
    constexpr float SLIDER_ROW_GAP  = 75.f;    // 纵向堆叠行距
    // 各滑条 Y 由 layoutForWindow 按 SLIDER_BOTTOM_MARGIN 左下锚定，不在此写死

    // ── 滑条颜色（统一在此改配色；alpha 维持原值）──
    inline const sf::Color SLIDER_BACKING(255, 255, 255, 30);   // 衬底（半透明）
    inline const sf::Color SLIDER_BAR(255, 255, 255, 120);      // 血条
    inline const sf::Color SLIDER_PENDING(255, 255, 255, 255);  // 待发/目标条（-10→Uint8 246，接近不透明白）
    inline const sf::Color SLIDER_TRI(255, 255, 255, 255);      // 指示三角
    inline const sf::Color SLIDER_VALUE(255, 255, 255, 196);    // 当前值文本
    inline const sf::Color SLIDER_LIMIT(255, 255, 255, 150);    // 上下限文本
    inline const sf::Color SLIDER_TICK_LINE(255, 255, 255, 120);// LogBar 刻度线
    inline const sf::Color SLIDER_TICK_TEXT(255, 255, 255, 150);// LogBar 刻度标签
    inline const sf::Color SLIDER_LABEL(255, 255, 255, 255);    // 滑动条标签（构造时赋值，不动态改）
    inline const sf::Color LOGBAR_LABEL(255, 255, 255, 255);    // 对数条标签（构造时赋值，不动态改）

    // ── 右上角：反应堆状态 ──
    constexpr float RIGHT_PANEL_Y0 = 60.f;    // 弹药面板顶部锚定 Y

    // ── 右上角：反应堆按钮组 ──
    constexpr float BTN_ROW_Y = 40.f;    // 顶部锚定 Y（x 由 layoutForWindow 右锚定）
    constexpr float BTN_W     = 140.f;
    constexpr float BTN_H     = 28.f;
    constexpr float BTN_GAP   = 6.f;

    // ── 右上角：弹药面板（行数由舰艇配置驱动，自上而下堆叠）──
    constexpr float AMMO_ROW_GAP = 60.f;      // 行距
    constexpr float AMMO_BAR_W   = 140.f;     // 血条宽
    constexpr float AMMO_BAR_H   = 10.f;      // 血条高

    // ── 菜单页按钮（主菜单/暂停共用）──
    constexpr float MENU_BTN_W  = 280.f;      // 按钮宽
    constexpr float MENU_BTN_H  = 60.f;       // 按钮高
    constexpr float MENU_BTN_DY = 75.f;       // 按钮垂直间距
    // 标题/按钮相对屏幕中心 (cx, cy) 的偏移
    constexpr float MENU_TITLE_DY = -300.f;   // 主菜单标题（上方）
    constexpr float MENU_FIRST_DY = -90.f;    // 首个按钮

    // ── 字体大小 ──
    constexpr unsigned int FONT_SIZE_NORMAL = 24;
    constexpr unsigned int FONT_SIZE_LARGE  = 48;
    constexpr unsigned int FONT_SIZE_TITLE  = 64;

    // ── FPS 显示（右下角锚定，位置由 layoutForWindow 计算）──

    // ── 四角锚定边距（相对窗口边缘的像素偏移；UI 固定像素不随窗口缩放）──
    // 设计参照 1600×1200，各角元素从边缘反推：右下角 = (1600-1400, 1200-1040) 等。
    // layoutForWindow 用 winSize − 边距 得到实际锚定坐标，左上角元素保持绝对偏移。
    constexpr float RIGHT_PANEL_MARGIN   = 200.f;   // 右上角弹药面板距右缘 (原 RIGHT_PANEL_X=1400)
    constexpr float SLIDER_BOTTOM_MARGIN = 160.f;   // 左下角滑条组距下缘   (原 SLIDER_PWR_Y=1040)
    constexpr float BTN_GROUP_W          = 5.f * BTN_W + 4.f * BTN_GAP;  // 反应堆按钮组总宽
    constexpr float BTN_RIGHT_MARGIN     = 300.f;   // 右上角按钮组右缘距窗口右缘 (右端对齐)
    constexpr float FPS_RIGHT_MARGIN     = 100.f;   // FPS 距右缘
    constexpr float FPS_BOTTOM_MARGIN    = 50.f;    // FPS 距下缘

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
