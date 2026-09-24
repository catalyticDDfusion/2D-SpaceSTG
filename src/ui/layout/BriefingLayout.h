#pragma once
#include <SFML/Graphics.hpp>

// ============================================================
// BriefingLayout — 出击简报页（选关 → 出击之间的中间页）专属排版
// ============================================================
// 只服务 BriefingPage。配色一律复用现成的，不在此重复定义：
//   背景压暗   → CommonLayout.h（DIM）
//   关卡名颜色 → LevelSelectLayout.h（BRIEF_TITLE，与选关页右侧标题同色）
//   按钮三态/文字 → WidgetLayout.h（组件出厂默认值，本页未覆盖）
//
// ★ 后续给本页加"装备选择"一类功能时，新增的排版常量继续往这里放。
// ============================================================
namespace BriefingLayout {

// ── 关卡名（标题）──
constexpr unsigned TITLE_SIZE   = 48;    // 字号
constexpr float    TITLE_Y_FRAC = 0.28f; // 标题 y = 窗口高 × 此值（水平居中于窗口）

// ── 按钮（角标布局：Back 左下 / Continue 右下）──
// ★ 数值与游戏既有页面保持一致（照抄现成模式，不另立新数）：
//   SettingsState::layoutForWindow → m_backButton.setPosition(50.f, h - 80.f)，尺寸 160×50
//   EditorSession::layoutForWindow  → m_backButton.setPosition(50.f, h - 80.f)，尺寸 160×50
constexpr float BTN_W        = 160.f;  // 按钮宽（同上两处的 Back）
constexpr float BTN_H        = 50.f;   // 按钮高（同上两处的 Back）
constexpr float BTN_MARGIN_X = 50.f;   // 距左右边缘（同上两处的 50.f）
constexpr float BTN_MARGIN_Y = 80.f;   // 距下边缘（同上两处的 h - 80.f）

} // namespace BriefingLayout
