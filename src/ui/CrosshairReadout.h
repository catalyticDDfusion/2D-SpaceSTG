#pragma once
#include <SFML/Graphics/RenderWindow.hpp>
#include "../contract/TelemetrySnapshot.h"
#include "Widget.h"   // TextRender

// ============================================================
// CrosshairReadout — 准心左下角的快捷武器读数
// ============================================================
class CrosshairReadout {
public:
    void draw(sf::RenderWindow& window, const TelemetrySnapshot& snap);
    // 固定坐标绘制（遥感画面内嵌）：无底色，位置不再依赖物理鼠标。
    void drawAt(sf::RenderWindow& window, const TelemetrySnapshot& snap,
                sf::Vector2f topLeft);

private:
    float prepareLines(const TelemetrySnapshot& snap);
    void drawLines(sf::RenderWindow& window, sf::Vector2f topLeft);

    TextRender m_lines[3];
    TextRender m_aim;
    float m_ratio[3] = {0.f, 0.f, 0.f};
    float m_prefixW = 0.f;
};
