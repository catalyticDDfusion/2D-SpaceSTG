#pragma once
#include <SFML/Graphics.hpp>

// 页面抽象基类：所有页面（主菜单、暂停、设置、关卡选择等）继承此类
class Page {
public:
    virtual ~Page() = default;

    // 处理事件，返回 true 表示事件已消费
    virtual void handleEvent(const sf::Event& event, sf::RenderWindow& window) = 0;

    // 每帧更新
    virtual void update(float deltaTime) = 0;

    // 渲染（使用屏幕坐标，调用者需确保已 setView(defaultView)）
    virtual void render(sf::RenderWindow& window) = 0;

    // 进入/离开页面时的回调，子类按需重写
    virtual void onEnter() {}
    virtual void onExit()  {}
};