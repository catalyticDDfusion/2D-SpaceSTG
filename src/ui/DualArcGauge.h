#pragma once
#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/Graphics/VertexArray.hpp>
#include <SFML/System/Vector2.hpp>
#include "Widget.h"   // TextRender

// ============================================================
// DualArcGauge — 功率 / 加力 的双弧仪表（一个组件，两个独立 shape）
// ============================================================
// 0° 正上方、顺时针为正：
//   左弧 加力 start=-150 sweep=+120；右弧 功率 start=150 sweep=-120。
// 两个 ArcShape 各自持有自己的 track/fill 与标签，互不合并；
// 组件只负责把它们放到同一圆心并一次绘制。上下与圆心留空。
class DualArcGauge {
public:
    DualArcGauge();
    void setPosition(const sf::Vector2f& center);
    void setValues(float powerPercent, float afterburnerPercent);
    void draw(sf::RenderWindow& window);

private:
    struct ArcShape {
        float startDeg = 0.f;
        float sweepDeg = 0.f;
        float minV = 0.f;
        float maxV = 100.f;
        float value = 0.f;
        const char* label = "";
        sf::VertexArray track{sf::PrimitiveType::TriangleStrip};
        sf::VertexArray fill{sf::PrimitiveType::TriangleStrip};
        TextRender text;
        TextRender labelText;
        bool init = false;
    };

    void buildArc(sf::VertexArray& va, float a0, float a1,
                  float rOuter, float rInner, sf::Color color) const;
    void drawShape(sf::RenderWindow& window, ArcShape& arc,
                   float rOuter, float rInner);

    sf::Vector2f m_center{0.f, 0.f};
    float        m_diameter = 190.f;
    ArcShape     m_leftArc;
    ArcShape     m_rightArc;
};
