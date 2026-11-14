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

private:
    TextRender m_lines[3];
    bool       m_init = false;   // 字号/颜色只写一次
};
