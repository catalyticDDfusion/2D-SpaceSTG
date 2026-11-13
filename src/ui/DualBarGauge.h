#pragma once
#include <SFML/Graphics/RectangleShape.hpp>
#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/System/Vector2.hpp>
#include "Widget.h"   // TextRender

// ============================================================
// DualBarGauge — 功率 / 加力 的双横条仪表（一个组件，两根独立条）
// ============================================================
class DualBarGauge {
public:
    DualBarGauge();
    void setCenter(const sf::Vector2f& center);   // 两根条整体中心（条高垂直中线）
    void setValues(float powerPercent, float afterburnerPercent);
    void draw(sf::RenderWindow& window);

private:
    struct Bar {
        const char* label = "";
        float minV = 0.f;
        float maxV = 100.f;
        float value = 0.f;
        float lastValue = 0.f;
        bool  hasLast = false;
        bool  changed = true;    // 数值较上一帧是否变化（决定亮度档）
        TextRender pct;
        TextRender name;
    };

    void drawBar(sf::RenderWindow& window, Bar& bar, float x, float y);

    sf::Vector2f m_center{0.f, 0.f};
    Bar m_afterburner;   // 左条：加力
    Bar m_power;         // 右条：功率
    sf::RectangleShape m_rect;   // 复用矩形：衬底 / 填充 / 封口
};
