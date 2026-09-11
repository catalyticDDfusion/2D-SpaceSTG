#pragma once
#include "Page.h"
#include "Widget.h"
#include "../world/aimBox.h"
#include <functional>

// ============================================================
// EditorMenuPage — 编辑器选择页（舰船编辑 / 模块编辑）
// ============================================================
// 结构照抄 LevelSelectPage：半透明背景 + 标题 + 按钮纵排 + 鼠标指示。
// 层级：主页 → 编辑器（本页）→ 舰船 / 模块。
// ============================================================

class EditorMenuPage : public Page {
public:
    EditorMenuPage();

    void handleEvent(const sf::Event& event, sf::RenderWindow& window) override;
    void update(float deltaTime) override;
    void render(sf::RenderWindow& window) override;
    void onEnter() override;
    void onExit() override;

    // 回调设置接口：进入舰船编辑器 / 模块编辑器 / 返回主页
    void setOnShip(std::function<void()> callback);
    void setOnModule(std::function<void()> callback);
    void setOnBack(std::function<void()> callback);

    // 根据窗口大小重新布局元素
    void layoutForWindow(const sf::RenderWindow& window);

private:
    TextRender titleText;
    Button shipButton;
    Button moduleButton;
    Button returnButton;
    MouseCrosshair mouseCrosshair; // 鼠标指示
    sf::RectangleShape backgroundDim;

    std::function<void()> onShip;
    std::function<void()> onModule;
    std::function<void()> onBack;
};
