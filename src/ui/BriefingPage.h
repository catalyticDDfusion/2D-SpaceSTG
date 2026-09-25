#pragma once
#include "Page.h"
#include "Widget.h"
#include "../world/aimBox.h"   // MouseCrosshair（OS 光标隐藏，需自绘）
#include <SFML/Graphics.hpp>
#include <functional>

// ============================================================
// BriefingPage — 出击页（选关 → 进关卡之间）：进游戏前的配置宿主
// ============================================================
// 全屏压暗（用 CommonLayout::DIM 而非实色：本页是浮层，下层选关页仍可见）
//   + 关卡名标题 + Continue / Back。
// 键盘 Esc / Enter 由 BriefingState 转成 requestBack() / requestContinue()，
//   与鼠标点击走同一条回调路径，不重复逻辑。
// ★ 后续"装备选择"一类进游戏前配置继续挂在本页。
// ============================================================
class BriefingPage : public Page {
public:
    BriefingPage();

    void handleEvent(const sf::Event& event, sf::RenderWindow& window) override;
    void update(float deltaTime) override;
    void render(sf::RenderWindow& window) override;
    void onEnter() override;
    void onExit() override;

    // ---- 回调设置 ----
    void setOnContinue(std::function<void()> callback);
    void setOnBack(std::function<void()> callback);

    // ---- 对外触发（键盘用；与点击按钮同一路径）----
    void requestContinue();
    void requestBack();

    // 要显示哪一关（查 Levels::findLevel 取名字）
    void setLevelId(int levelId) { m_levelId = levelId; }

    // 根据窗口大小重新布局元素
    void layoutForWindow(const sf::RenderWindow& window);

private:
    void refreshTitle();   // 按 m_levelId 刷新标题文字（找不到该关则留空）

    int m_levelId = -1;

    sf::RectangleShape m_backgroundDim;   // 全屏压暗（下层选关页仍可见）
    TextRender m_title;                   // 关卡名
    Button m_continueButton;              // "Continue" → 进入关卡
    Button m_backButton;                  // "Back"     → 返回选关页
    MouseCrosshair m_mouseCrosshair;      // 自绘鼠标

    std::function<void()> m_onContinue;
    std::function<void()> m_onBack;
};
