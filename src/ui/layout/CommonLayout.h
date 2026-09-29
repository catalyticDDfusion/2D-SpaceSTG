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

// ── 玩家蓝（全 UI 唯一的【我方 / 选中 / 激活 / 强调】蓝）──
// ★ 真源 = aimBox 的 playerBox（`world/aimBox.cpp` 里 sf::Color(51,153,255)）与
//   小地图 MinimapLayout::SELF_COLOR。UI 里这类蓝一律取它，
//   **不要再写 (120,200,255)**（旧强调蓝已全量替换完毕，2026-09-29）。
// ★ alpha 不统一：各使用点自己传（`playerBlueAlpha(a)`）—— 文字/弧/条各自需要的透明度不同。
inline const sf::Color PLAYER_BLUE(51, 153, 255);

// 同色、指定 alpha（半透明变体：条填充 / 弧 / 标记等）
inline sf::Color playerBlueAlpha(std::uint8_t a) {
    return sf::Color(PLAYER_BLUE.r, PLAYER_BLUE.g, PLAYER_BLUE.b, a);
}

} // namespace CommonLayout
