#pragma once
#include "Page.h"
#include "Widget.h"
#include "../world/aimBox.h"
#include <functional>

// ============================================================
// LevelSelectPage — 关卡选择页面
// ============================================================
// 结构照抄 MainMenuPage：半透明背景 + 标题 + 按钮纵排 + 鼠标指示。
// 提供 2 个测试关卡按钮（Level 01 / Level 02）+ Return 按钮。
// ============================================================

class LevelSelectPage : public Page {
public:
    LevelSelectPage();

    void handleEvent(const sf::Event& event, sf::RenderWindow& window) override;
    void update(float deltaTime) override;
    void render(sf::RenderWindow& window) override;
    void onEnter() override;
    void onExit() override;

    // 回调设置接口：选中某关（传关卡序号 1/2）／返回上一层
    void setOnSelectLevel(std::function<void(int)> callback);
    void setOnBack(std::function<void()> callback);

    // 根据窗口大小重新布局元素
    void layoutForWindow(const sf::RenderWindow& window);

private:
    TextRender titleText;
    Button level1Button;
    Button level2Button;
    Button returnButton;
    MouseCrosshair mouseCrosshair; // 鼠标指示
    sf::RectangleShape backgroundDim;

    std::function<void(int)> onSelectLevel;
    std::function<void()> onBack;
};
