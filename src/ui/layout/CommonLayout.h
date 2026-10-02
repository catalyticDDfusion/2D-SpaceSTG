#pragma once
#include <SFML/Graphics.hpp>
#include "../../core/Palette.h"   // 唯一真源

// ============================================================
// CommonLayout — 跨页面共用的 UI 配色
// ============================================================
// ★ 色值真源已上移到 `core/Palette.h`；本文件只保留【名字】（别名）。
//   改配色去 Palette.h，这里不再写色值。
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
inline sf::Color DIM;   // ★ 值见 refreshColors()（运行期可改）
inline void refreshColors() { DIM = Palette::alpha(Palette::DIM, Palette::A_LABEL); }
inline const bool kColorsInit = (refreshColors(), true);

// ── 玩家蓝的 alpha 变体（全 UI 唯一的【我方 / 选中 / 激活 / 强调】蓝）──
// ★ 色值真源 = Palette::PLAYER_BLUE（同 aimBox 的 playerBox 与小地图 SELF_COLOR）。
//   各使用点自己传 alpha —— 文字/弧/条需要的透明度不同，所以本文件只暴露这个变体函数。
inline sf::Color playerBlueAlpha(std::uint8_t a) {
    return Palette::alpha(Palette::PLAYER_BLUE, a);
}

} // namespace CommonLayout
