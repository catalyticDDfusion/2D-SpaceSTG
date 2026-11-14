#pragma once
#include <SFML/Graphics/Color.hpp>
#include <SFML/System/Vector2.hpp>

// ============================================================
// RenderTypes — 渲染层与模拟层共享的纯数据类型
// ============================================================
// 只放 POD：模拟层可以用它们描述"要画什么"，而不 include 渲染器。

enum class ShipRenderStyle {
    Realistic,
    DamageSchematic,
};

// 炮管渲染描述（世界坐标）：矩形从根部 root 沿 dir 伸出 length_m，半宽 halfWidth_m。
struct BarrelRenderInfo {
    sf::Vector2f root;          // 根部/枢轴世界坐标（centered 时是矩形几何中心）
    sf::Vector2f dir;           // 炮管世界单位向量（指向炮口）
    float        length_m    = 0.f;
    float        halfWidth_m = 0.f;
    int          moduleId    = -1;
    bool         alive       = false;
    bool         centered    = false;
};
