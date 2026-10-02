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
    /// 返回 true = 本控件消费了该事件
    virtual bool handleEvent(const sf::Event& event, const sf::RenderWindow& window,
                             CommandQueue& cmdQueue) = 0;
    virtual void render(sf::RenderWindow& window) = 0;
    /// 窗口尺寸变化时重排位置（四角锚定；默认不动）
    virtual void layoutForWindow(const sf::RenderWindow& window) {}
};
