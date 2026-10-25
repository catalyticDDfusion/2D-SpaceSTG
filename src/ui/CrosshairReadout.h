#pragma once
#include <SFML/Graphics/RenderWindow.hpp>
#include "../contract/TelemetrySnapshot.h"
#include "Widget.h"   // TextRender

// ============================================================
// CrosshairReadout — 准心左下角的快捷武器读数
// ============================================================
// 每帧从快照取当前主炮槽 / 反舰弹 / 拦截弹，画三行（弹种 + 当前/容量 + 百分比）；
// 主炮行附 autoAIM ON/OFF。纯显示，位置锚定鼠标（见 CrosshairReadoutLayout）。
class CrosshairReadout {
public:
    void draw(sf::RenderWindow& window, const TelemetrySnapshot& snap);

private:
    TextRender m_lines[3];
    bool       m_init = false;   // 字号/颜色只写一次
};
