#pragma once

#include <vector>
#include <SFML/Graphics/Color.hpp>

// ============================================================
// ShipRenderer — 舰船程序化渲染器
// ============================================================
// 把 ArmorSystem 渲染成"真正的舰船":
//   体积填充(包络层内部深色) → 模块填充 → 甲带(折线外边框)。
// 渲染器只消费 ArmorSystem 的通用状态(layer序号/plate几何/块厚/material/模块健康),
// 不认层名、不认模块类型 —— 与护甲模型的物理责任完全解耦。
// 甲带是每块板自身的带: 外缘=甲板线段本身 (全带宽压向船内), 带宽=厚度×缩放
// (物理真实, 1px 下限); 毁块处断开成缺口。损伤用颜色表达: 剩余越薄越红橙。
// 不再分组建链/转角均值 —— 块与块独立渲染, 无邻居可配错。
//
// F9 可在"舰船渲染 / 旧线框(armor.Draw)"之间切换(开关存于 .cpp 匿名命名空间,
// 避免头文件 inline/static 导致的每 TU 一份)。
// ============================================================

class ArmorSystem;
namespace sf { class RenderTarget; }

namespace ShipRenderer {
    // 绘制一艘舰船(世界坐标已由 armor.LocalToWorld 应用)。
    // 接受 RenderTarget(RenderWindow / RenderTexture 均可,便于离屏验证)。
    // highlightLayers: 要黄绿提亮的 hull 层 id 集合(编辑器多选层高亮;游戏内默认空 = 不高亮)。
    //   层 id = 装配顺序里的 ArmorSystem 层号,与 cfg.layers 下标一一对应
    //   (见 ShipHardware::BuildArmorGeometry 的按序 AddLayer 不变量)。
    // highlightModules: 要黄绿提亮的模块 id 集合(编辑器当前编辑模块;游戏内默认空)。
    //   模块板 layerId 不可靠,必须按 moduleId 高亮(与 cfg.modules 下标对齐)。
    void draw(sf::RenderTarget& target, const ArmorSystem& armor,
              const std::vector<int>& highlightLayers = {},
              const std::vector<int>& highlightModules = {});

    // 选中层高亮黄绿基色。唯一的颜色真源：甲带提亮(highlightTint)与编辑器行底色
    // 都从它派生，调色只改这一处。
    sf::Color highlightColor();

    // 线框调试开关(F9)。
    bool isWireframe();
    void toggleWireframe();
}
