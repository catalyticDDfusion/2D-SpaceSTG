#pragma once
#include <SFML/Graphics.hpp>
#include "../../core/Palette.h"   // 唯一真源

// ============================================================
// CommonLayout — 跨页面共用的 UI 配色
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
inline sf::Color playerBlueAlpha(std::uint8_t a) {
    return Palette::alpha(Palette::PLAYER_BLUE, a);
}

} // namespace CommonLayout
