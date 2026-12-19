#pragma once
#include <SFML/Graphics.hpp>

// 页面抽象基类：主菜单、关卡选择、简报、暂停、编辑器入口共用的接口
class Page {
public:
    virtual ~Page() = default;

    virtual void handleEvent(const sf::Event& event, sf::RenderWindow& window) = 0;

    virtual void update(float deltaTime) = 0;

    virtual void render(sf::RenderWindow& window) = 0;

    virtual void onEnter() {}
    virtual void onExit()  {}
};
