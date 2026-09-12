#pragma once
#include "Page.h"
#include "Widget.h"
#include "../world/aimBox.h"
#include <functional>
#include <vector>

// ============================================================
// LevelSelectPage — 关卡选择页面
// ============================================================
// 结构照抄 MainMenuPage：半透明背景 + 标题 + 按钮纵排 + 鼠标指示。
// 关卡按钮【由 Levels::allLevels() 动态生成】（数量 = 关卡表条目数，顺序 = 表顺序），
// 新增关卡只需改关卡表，无需改本页；再加一个 Return 按钮。
// ============================================================

class LevelSelectPage : public Page {
public:
    LevelSelectPage();

    void handleEvent(const sf::Event& event, sf::RenderWindow& window) override;
    void update(float deltaTime) override;
    void render(sf::RenderWindow& window) override;
    void onEnter() override;
    void onExit() override;

    // 回调设置接口：选中某关（传关卡表中该条的 id，即标识符而非下标）／返回上一层
    void setOnSelectLevel(std::function<void(int)> callback);
    void setOnBack(std::function<void()> callback);

    // 根据窗口大小重新布局元素
    void layoutForWindow(const sf::RenderWindow& window);

private:
    TextRender titleText;
    std::vector<Button> levelButtons;  // 每关一个，索引与 Levels::allLevels() 对齐
    Button returnButton;
    MouseCrosshair mouseCrosshair; // 鼠标指示
    sf::RectangleShape backgroundDim;

    std::function<void(int)> onSelectLevel;
    std::function<void()> onBack;
};
