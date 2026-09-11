#pragma once
#include "Page.h"
#include "Widget.h"
#include "../world/aimBox.h"
#include <functional>

class MainMenuPage : public Page {
public:
    MainMenuPage();

    void handleEvent(const sf::Event& event, sf::RenderWindow& window) override;
    void update(float deltaTime) override;
    void render(sf::RenderWindow& window) override;
    void onEnter() override;
    void onExit() override;

    // 回调设置接口：Game 类在构造时注入回调
    void setOnStartGame(std::function<void()> callback);
    void setOnExitGame(std::function<void()> callback);
    void setOnSettings(std::function<void()> callback);
    void setOnEditor(std::function<void()> callback);

    // 根据窗口大小重新布局元素
    void layoutForWindow(const sf::RenderWindow& window);

private:
    TextRender titleText;
    Button startButton;
    Button editorButton;
    Button settingsButton;
    Button exitButton;
    MouseCrosshair mouseCrosshair; // 鼠标指示
    sf::RectangleShape backgroundDim;

    std::function<void()> onStartGame;
    std::function<void()> onExitGame;
    std::function<void()> onSettings;
    std::function<void()> onEditor;
};