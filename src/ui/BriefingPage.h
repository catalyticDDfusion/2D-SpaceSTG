#pragma once
#include "Page.h"
#include "Widget.h"
#include "../world/aimBox.h"
#include <functional>

// ============================================================
// BriefingPage — 任务简报页面
// ============================================================
// 结构照抄 MainMenuPage/PausePage：半透明背景 + 标题 + 按钮 + 鼠标指示。
// 简报内容暂不填写（占位文字），仅显示所选中关卡序号。
// Launch → 进入游戏；Return → 返回关卡选择。
// ============================================================

class BriefingPage : public Page {
public:
    explicit BriefingPage(int levelId);

    void handleEvent(const sf::Event& event, sf::RenderWindow& window) override;
    void update(float deltaTime) override;
    void render(sf::RenderWindow& window) override;
    void onEnter() override;
    void onExit() override;

    // 回调设置接口：进入游戏／返回上一层
    void setOnStart(std::function<void()> callback);
    void setOnBack(std::function<void()> callback);

    // 根据窗口大小重新布局元素
    void layoutForWindow(const sf::RenderWindow& window);

private:
    TextRender titleText;
    TextRender levelText;   // 显示当前关卡（如 "Level 01"）
    TextRender infoText;    // 简报占位（暂无内容）
    Button startButton;
    Button returnButton;
    MouseCrosshair mouseCrosshair; // 鼠标指示
    sf::RectangleShape backgroundDim;

    std::function<void()> onStart;
    std::function<void()> onBack;
};
