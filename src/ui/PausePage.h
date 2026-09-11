#pragma once
#include "Page.h"
#include "Widget.h"
#include "../world/aimBox.h"
#include <functional>

class PausePage : public Page {
public:
    PausePage();

    void handleEvent(const sf::Event& event, sf::RenderWindow& window) override;
    void update(float deltaTime) override;
    void render(sf::RenderWindow& window) override;
    void onEnter() override;
    void onExit() override;

    // 回调设置接口
    void setOnResume(std::function<void()> callback);
    void setOnReturnToMenu(std::function<void()> callback);

    // 根据窗口大小重新布局
    void layoutForWindow(const sf::RenderWindow& window);

private:
    sf::RectangleShape overlay;   // 半透明遮罩
    TextRender pauseLabel;
    Button resumeButton;
    Button returnButton;
    MouseCrosshair mouseCrosshair;

    std::function<void()> onResume;
    std::function<void()> onReturnToMenu;
};