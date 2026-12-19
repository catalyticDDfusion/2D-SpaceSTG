#pragma once

#include <vector>
#include <SFML/Graphics/Color.hpp>
#include <SFML/System/Vector2.hpp>
#include "../contract/RenderTypes.h"

// ============================================================
// ShipRenderer — 舰船程序化渲染器
// ============================================================
// 甲带是每块板自身的带: 外缘=甲板线段本身 (全带宽压向船内), 带宽=厚度×缩放
// (物理真实, 1.5px 下限); 毁块处断开成缺口。损伤用颜色表达: 剩余越薄越红橙。
//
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
    // barrels: 炮管列表(世界坐标)。层序: 体积 → 炮管 → 模块填充 → 甲带,
    //   模块填充盖住炮管根部 (炮管装在模块下方)。
    // wreck: 残骸(ownerType −1)。★ 残骸的【模块填充】与【模块甲带】都不再表达
    //   "该模块已被击毁"（填充撤销烧毁红/压暗，甲带撤销 IsModuleDestroyed 的烧灼红）。
    //   ★ 两条"真实损伤"通道不受影响：甲块剩余厚度(rem)驱动的受击红橙渐变、
    //     以及外壳甲片(moduleId<0)的全部配色 —— 残骸照样按实际破损程度泛红。
    // plateFlash: 仅 DamageSchematic 使用；下标同甲片下标，alpha>0 的项覆盖该甲片甲带颜色。
    void draw(sf::RenderTarget& target, const ArmorSystem& armor,
              const std::vector<int>& highlightLayers = {},
              const std::vector<int>& highlightModules = {},
              const std::vector<BarrelRenderInfo>& barrels = {},
              bool wreck = false,
              ShipRenderStyle style = ShipRenderStyle::Realistic,
              const std::vector<sf::Color>* plateFlash = nullptr);

    sf::Color highlightColor();
}
