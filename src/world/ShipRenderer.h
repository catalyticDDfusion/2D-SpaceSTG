#pragma once

#include <vector>
#include <SFML/Graphics/Color.hpp>
#include <SFML/System/Vector2.hpp>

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

// 渲染意图 —— 决定用哪套配色、要不要压暗。调用方只声明"这是给谁看的"，
// 具体色值与压暗策略由渲染器内部决定（色值单一真源 = ShipPalette.h）。
//   Realistic       : 主视图 / 编辑器 / 主菜单预览。材质本色 + 损伤红橙 + 残骸/健康度压暗。
//   DamageSchematic : 损伤示意图。全套换色（甲带 绿-黄-红 / 模块与煰管 绿-红），
//                     不压暗、不混烧灼、不受残骸豁免；★ 背景（体积填充）配色照旧。
enum class ShipRenderStyle {
    Realistic,
    DamageSchematic,
};

// 炮管渲染描述 (POD; 世界坐标; 根部枢转, 非几何中心)。
// 矩形: 根部 root 沿 dir 伸出 length_m, 半宽 halfWidth_m。纯视觉, 无碰撞。
// 由实体层从 Gun/Ciws 运行时状态组装 (mountPoint/barrelWorldDir/barrel()/模块健康)。
struct BarrelRenderInfo {
    sf::Vector2f root;          // 根部世界坐标 (炮台挂架点)
    sf::Vector2f dir;           // 炮管世界单位向量 (指向炮口)
    float        length_m    = 0.f;
    float        halfWidth_m = 0.f;
    int          moduleId    = -1;   // 所属模块 id → 模块配色; -1 = 未绑定回退
    bool         alive       = false;
};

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
    //   模块加红只用于存活舰船表达"这个模块没了"；残骸的整体破碎已由甲带缺口 +
    //   甲片损伤色表达，模块再变红只会糊成一片。
    //   ★ 两条"真实损伤"通道不受影响：甲块剩余厚度(rem)驱动的受击红橙渐变、
    //     以及外壳甲片(moduleId<0)的全部配色 —— 残骸照样按实际破损程度泛红。
    //   ★ style：渲染意图（见 ShipRenderStyle）。Realistic = 主视图/编辑器；
    //     DamageSchematic = 损伤示意图（全套换色、不压暗）。
    void draw(sf::RenderTarget& target, const ArmorSystem& armor,
              const std::vector<int>& highlightLayers = {},
              const std::vector<int>& highlightModules = {},
              const std::vector<BarrelRenderInfo>& barrels = {},
              bool wreck = false,
              ShipRenderStyle style = ShipRenderStyle::Realistic);

    // 选中层高亮黄绿基色。唯一的颜色真源：甲带提亮(highlightTint)与编辑器行底色
    // 都从它派生，调色只改这一处。
    sf::Color highlightColor();

    // 线框调试开关(F9)。
    bool isWireframe();
    void toggleWireframe();
}
