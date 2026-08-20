#pragma once
#include <SFML/Graphics.hpp>

// ============================================================
// ShipPalette.h — 统一配色（单一真源）
// ============================================================
// 所有舰船渲染颜色在此定义。ShipRenderer（主渲染）、ArmorSystem（线框）
// 及编辑器共用。用户调整配色只改这里。
// 当前色值 = 升级前的现有值，待用户指定新配色。
// ============================================================

namespace ShipPalette {

    // ── 船体填充 ──
    inline constexpr sf::Color hullFill(14, 20, 28);           // 体积填充（近黑深钢蓝）
    inline constexpr sf::Color moduleFill(45, 50, 56);         // 模块填充（统一深灰：比舰船填充亮、明显暗于甲带）
    inline constexpr sf::Color moduleFallback(150, 150, 160);  // 模块甲带无定义色兜底

    // ── 材料色（materialColor 表）──
    inline constexpr sf::Color steel(132, 141, 158);           // 冷钢蓝灰
    inline constexpr sf::Color tungsten(96, 100, 118);         // 深蓝灰
    inline constexpr sf::Color aluminum(186, 192, 204);        // 亮银
    inline constexpr sf::Color titanium(176, 166, 150);        // 暖钛灰
    inline constexpr sf::Color materialFallback(150, 150, 160);

    // ── 高亮（编辑器选中层/模块）— ShipRenderer::highlightColor 唯一真源 ──
    inline constexpr sf::Color highlight(168, 226, 60);        // 黄绿

    // ── 损伤 ──
    inline constexpr sf::Color burn(255, 80, 40);              // 烧灼红橙（shadeDamage 顶值）

}  // namespace ShipPalette
