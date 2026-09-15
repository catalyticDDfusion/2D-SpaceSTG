#pragma once
#include <SFML/Graphics.hpp>

// ============================================================
// CommonLayout — 跨页面共用的 UI 配色
// ============================================================
// 只放【多个页面都在用】的颜色。页面/组件专属配色各归其位：
//   HUD / 信息窗 → DefaultLayout.h（namespace HUDLayout）
//   菜单背景压暗 → 本文件（namespace CommonLayout）
//   暂停界面     → PauseLayout.h
//   放射转盘     → RadialMenuLayout.h
//   反应堆车钟   → TelegraphLayout.h
//   关卡选择简报 → LevelSelectLayout.h
//   关卡结算面板 → LevelEndLayout.h
//   Widget 组件库默认值 → WidgetLayout.h
// ============================================================
namespace CommonLayout {

// ── 菜单类页面的背景压暗 ──
// 半透明黑：压暗底层画面，保证前景转盘/文字可读（alpha 越大越暗）。
// 使用点：MainMenuPage / LevelSelectPage 的 backgroundDim。
inline const sf::Color DIM(0, 0, 0, 180);

} // namespace CommonLayout
