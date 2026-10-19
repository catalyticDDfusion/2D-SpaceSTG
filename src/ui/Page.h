#pragma once
#include <SFML/Graphics.hpp>

// 页面抽象基类：所有页面（主菜单、暂停、设置、关卡选择等）继承此类
class Page {
public:
    virtual ~Page() = default;

    virtual void handleEvent(const sf::Event& event, sf::RenderWindow& window) = 0;

    virtual void update(float deltaTime) = 0;

    virtual void render(sf::RenderWindow& window) = 0;

    virtual void onEnter() {}
    virtual void onExit()  {}
};
