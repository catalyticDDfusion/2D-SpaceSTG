#pragma once

// ============================================================
// ShipRenderer — 舰船程序化渲染器
// ============================================================
// 把 ArmorSystem 渲染成"真正的舰船":
//   体积填充(包络层内部深色) → 模块填充 → 甲带(折线外边框)。
// 渲染器只消费 ArmorSystem 的通用状态(layer序号/plate几何/块厚/material/模块健康),
// 不认层名、不认模块类型 —— 与护甲模型的物理责任完全解耦。
// 甲带是连续折线: 每 (layer, module) 组排成环, 带宽由原始厚度决定 (屏幕恒定饱和),
// 转角法线均值平滑; 毁块处断开成缺口。损伤用颜色表达: 剩余越薄越红橙。
//
// F9 可在"舰船渲染 / 旧线框(armor.Draw)"之间切换(开关存于 .cpp 匿名命名空间,
// 避免头文件 inline/static 导致的每 TU 一份)。
// ============================================================

class ArmorSystem;
namespace sf { class RenderTarget; }

namespace ShipRenderer {
    // 绘制一艘舰船(世界坐标已由 armor.LocalToWorld 应用)。
    // 接受 RenderTarget(RenderWindow / RenderTexture 均可,便于离屏验证)。
    void draw(sf::RenderTarget& target, const ArmorSystem& armor);

    // 线框调试开关(F9)。
    bool isWireframe();
    void toggleWireframe();
}
