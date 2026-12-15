#pragma once
#include <SFML/Graphics/RectangleShape.hpp>
#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/System/Vector2.hpp>
#include "Widget.h"   // TextRender

// ============================================================
// DualBarGauge — 底部居中的 PROPULSION 卡片（功率 / 加力两行）
// ============================================================
class DualBarGauge {
public:
    DualBarGauge();
    void setCenter(const sf::Vector2f& center);   // 卡片中心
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
        bool  percentText = true; // true = 直接显示百分比；false = 显示倍率（油门 0.25..4.0）
        TextRender valueText;
        TextRender name;
        TextRender limitLo;       // 条下方的量程下限
        TextRender limitHi;       // 条下方的量程上限
    };

    void drawRow(sf::RenderWindow& window, Bar& bar, float cardX, float cardY, int row);

    sf::Vector2f m_center{0.f, 0.f};
    Bar m_power;         // 第一行：油门
    Bar m_afterburner;   // 第二行：加力
    TextRender m_title;
    sf::RectangleShape m_rect;   // 复用矩形：底轨 / 填充
};
