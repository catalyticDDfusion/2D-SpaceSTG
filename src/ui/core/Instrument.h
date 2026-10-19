#pragma once
#include <SFML/Graphics.hpp>
#include "../../contract/TelemetrySnapshot.h"

// ============================================================
// Instrument — 显示元素基类 (只读)
// ============================================================
// 每个 Instrument 知道自己要显示什么数据，
// bind() 更新内部状态，render() 绘制。
// ============================================================

class Instrument {
public:
    virtual ~Instrument() = default;
    virtual void bind(const TelemetrySnapshot& snap) = 0;
    virtual void render(sf::RenderWindow& window) = 0;
    virtual void layoutForWindow(const sf::RenderWindow& window) {}
};
