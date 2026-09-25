#pragma once
#include <SFML/Graphics.hpp>
#include <cstdint>

// ============================================================
// DefaultLayout — 布局常量
// ============================================================
// 集中管理 HUD 中所有元素的屏幕坐标。
// 改布局只需编辑此文件，不碰逻辑代码。
// ============================================================

namespace HUDLayout {

// ── 信息窗（HudWindow）背景透明度 ──
// HUD 信息窗背景纯透明（0），只留文字/滑条/标题栏；
// 车钟扇弧透明度已拆开独立控制，见 TelegraphLayout::TELEGRAPH_ARC_ALPHA。
constexpr std::uint8_t HUD_WINDOW_ALPHA = 0;

// ── 左上角：状态读数 ──
constexpr float LEFT_READOUT_X = 40.f;
constexpr float LEFT_READOUT_Y0 = 74.f; // 内容首行 y（使框顶紧贴窗口上缘 = 0）
constexpr float LEFT_READOUT_DY = 75.f; // 行高（滑条+标签整体堆叠间距）
constexpr float LOGBAR_H = 16.f;        // 对数条高度（流率/功率/压强）

// ── 左下角：滑条组（横向半透明血条，手动排布可微调）──
constexpr float SLIDER_X0 = 40.f;      // 血条左上角 x
constexpr float SLIDER_BAR_W = 240.f;  // 血条宽
constexpr float SLIDER_BAR_H = 16.f;   // 血条高
constexpr float SLIDER_ROW_GAP = 75.f; // 纵向堆叠行距
// 各滑条 Y 由 layoutForWindow 按 SLIDER_BOTTOM_MARGIN 左下锚定，不在此写死

// ── 滑条颜色（统一在此改配色；alpha 维持原值）──
inline const sf::Color SLIDER_BACKING(255, 255, 255, 30); // 衬底（半透明）
inline const sf::Color SLIDER_BAR(255, 255, 255, 120);    // 血条
inline const sf::Color
    SLIDER_PENDING(255, 255, 255,
                   255); // 待发/目标条（-10→Uint8 246，接近不透明白）
inline const sf::Color SLIDER_TRI(255, 255, 255, 255);       // 指示三角
inline const sf::Color SLIDER_VALUE(255, 255, 255, 196);     // 当前值文本
inline const sf::Color SLIDER_LIMIT(255, 255, 255, 150);     // 上下限文本
inline const sf::Color SLIDER_TICK_LINE(255, 255, 255, 120); // LogBar 刻度线
inline const sf::Color SLIDER_TICK_TEXT(255, 255, 255, 150); // LogBar 刻度标签
inline const sf::Color SLIDER_LABEL(255, 255, 255,
                                    255); // 滑动条标签（构造时赋值，不动态改）
inline const sf::Color LOGBAR_LABEL(255, 255, 255,
                                    255); // 对数条标签（构造时赋值，不动态改）

// ── 右上角：反应堆车钟（布局/手感常量见 layout/TelegraphLayout.h）──

// ── 左侧第二列：弹药面板（行数由舰艇配置驱动，默认折叠）──
constexpr float AMMO_LEFT_X =
    520.f; // 弹药血条左锚定 x（标签在血条左侧，需留出空间）
constexpr float AMMO_TOP_Y = 74.f;   // 面板顶部锚定 y（使框顶紧贴窗口上缘 = 0）
constexpr float AMMO_ROW_GAP = 60.f; // 行距
constexpr float AMMO_BAR_W = 140.f;  // 血条宽
constexpr float AMMO_BAR_H = 10.f;   // 血条高
// 主炮弹种切换按钮（贴在弹药面板基区下缘；位置由 GameUI 跟着行数算）
constexpr float AMMO_BTN_W = 240.f;
constexpr float AMMO_BTN_H = 32.f;
constexpr float AMMO_BTN_GAP = 14.f;  // 与最后一行弹药的间距

// ── 可折叠信息窗（HudWindow）──
// 每个可拖拽信息框顶部有一条无装饰标题栏（仅标题文字 + 右侧斜切三角按钮），
// 点击三角平滑折叠/展开（折叠后只剩标题栏高度）。
constexpr float HUD_WINDOW_PAD =
    10.f; // 框相对内容基区的外扩（框边 = 基区 - 此值）
constexpr float HUD_SNAP_DISTANCE = 60.f;   // 拖动松手时距窗口边缘多近自动吸附
constexpr float HUD_TITLE_H = 24.f;         // 标题栏高度（折叠后框高）
constexpr unsigned int HUD_TITLE_FONT = 18; // 标题文字字号
constexpr float HUD_TITLE_TEXT_DX = 10.f;   // 标题文字距标题栏左缘
constexpr float HUD_FOLD_SECONDS = 0.18f;   // 折叠/展开动画时长（秒）
constexpr float HUD_ARROW_W = 12.f;        // 斜切三角宽
constexpr float HUD_ARROW_H = 12.f;        // 斜切三角高
constexpr float HUD_ARROW_MARGIN = 8.f;    // 三角距标题栏右缘
// 锁定按钮（位于折叠三角左侧；锁定 = 不可拖动，默认锁定）
constexpr float HUD_LOCK_W = 12.f;         // 锁按钮宽
constexpr float HUD_LOCK_H = 12.f;         // 锁按钮高
constexpr float HUD_LOCK_GAP = 8.f;        // 锁与折叠三角的间距
inline const sf::Color HUD_LOCK_ON(255, 255, 255, 235);   // 锁定（白）
inline const sf::Color HUD_LOCK_OFF(140, 150, 170, 150);  // 解锁（暗）
inline const sf::Color HUD_TITLE_TEXT(230, 235, 245, 230); // 标题文字
inline const sf::Color HUD_ARROW(200, 210, 225, 220);      // 斜切三角
// 信息窗背景（alpha 由 HUD_WINDOW_ALPHA 统一控制，见本文件顶部）
inline const sf::Color HUD_BOX(128, 128, 128, HUD_WINDOW_ALPHA);

// ── 菜单页按钮（主菜单/暂停共用）──
constexpr float MENU_BTN_W = 280.f; // 按钮宽
constexpr float MENU_BTN_H = 60.f;  // 按钮高
constexpr float MENU_BTN_DY = 75.f; // 按钮垂直间距
// 标题/按钮相对屏幕中心 (cx, cy) 的偏移
constexpr float MENU_TITLE_DY = -300.f; // 主菜单标题（上方）
constexpr float MENU_FIRST_DY = -90.f;  // 首个按钮

// ── 字体大小 ──
constexpr unsigned int FONT_SIZE_NORMAL = 24;
constexpr unsigned int FONT_SIZE_LARGE = 48;
constexpr unsigned int FONT_SIZE_TITLE = 64;

// ── FPS 显示（右下角锚定，位置由 layoutForWindow 计算）──

// ── 四角锚定边距（相对窗口边缘的像素偏移；UI 固定像素不随窗口缩放）──
// 设计参照 1600×1200，各角元素从边缘反推：右下角 = (1600-1400, 1200-1040) 等。
// layoutForWindow 用 winSize − 边距 得到实际锚定坐标，左上角元素保持绝对偏移。
constexpr float SLIDER_BOTTOM_MARGIN =
    40.f; // 左下角滑条组距下缘（使框底紧贴窗口下缘 = H）
constexpr float FPS_BOTTOM_MARGIN = 50.f; // FPS 距下缘（底部居中）

// ── 颜色 ──
inline const sf::Color TEXT_NORMAL(255, 255, 255, 255);
inline const sf::Color TEXT_WARN(255, 200, 50, 255);
inline const sf::Color TEXT_DANGER(255, 80, 80, 255);
inline const sf::Color TEXT_OK(80, 255, 120, 255);

} // namespace HUDLayout
