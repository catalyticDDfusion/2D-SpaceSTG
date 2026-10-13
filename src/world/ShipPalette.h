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
    inline constexpr sf::Color ccComposite(74, 76, 80);        // 深碳灰
    inline constexpr sf::Color uhmwpe(206, 208, 202);          // 浅米白
    inline constexpr sf::Color materialFallback(150, 150, 160);

    // ── 高亮（编辑器选中层/模块）— ShipRenderer::highlightColor 唯一真源 ──
    inline constexpr sf::Color highlight(168, 226, 60);        // 黄绿

    // ── 损伤 ──
    inline constexpr sf::Color burn(255, 80, 40);              // 烧灼红橙（shadeDamage 顶值）

    // ── 损伤示意图（ShipRenderStyle::DamageSchematic）专用：绿-黄-红 ──
    // ★ 只给示意图用：全套换色（甲带/煰管/模块填充）且【不压暗、不混烧灼】——
    //   示意图要的是"一眼看出哪破了"，不是质感。
    //   ★ 背景（体积填充 hullFill）不受影响，仍走上一条配色。
    struct SchematicPalette {
        sf::Color plateOk, plateMid, plateDead;   // 甲片三档（按剩余厚度【连续】插值）
        sf::Color moduleOk, moduleDead;           // 模块填充 / 煰管
    };
    inline constexpr SchematicPalette damageSchematic{
        // plateOk：硬编码 = UI 雷达绿的当前 RGB；刻意不引用 Palette ——
        //   将来改 UI 配色不会连带改这张示意图的绿。
        sf::Color( 90, 219, 120),   // plateOk    健康绿
        sf::Color(245, 235,  60),   // plateMid   正黄（不是金黄）
        sf::Color(235,  70,  60),   // plateDead   红
        sf::Color( 60, 150,  90),   // moduleOk   绿 —— 比甲片暗一档，留明度台阶
        sf::Color(200,  55,  50),   // moduleDead 红 —— 同上下调一档
    };

}  // namespace ShipPalette
