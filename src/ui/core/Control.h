#pragma once
#include <SFML/Graphics.hpp>
#include "../../contract/CommandQueue.h"

// ============================================================
// UIControl — 输入元素基类 (只写)
// ============================================================
// 接收 SFML 事件，产生 UICommand 推入 CommandQueue。
// ============================================================

class UIControl {
public:
    virtual ~UIControl() = default;
    virtual bool handleEvent(const sf::Event& event, const sf::RenderWindow& window,
                             CommandQueue& cmdQueue) = 0;
    virtual void render(sf::RenderWindow& window) = 0;
    virtual void layoutForWindow(const sf::RenderWindow& window) {}
};
