#pragma once
#include "Page.h"
#include "Widget.h"
#include "../world/aimBox.h"   // MouseCrosshair（OS 光标隐藏，需自绘）
#include <SFML/Graphics.hpp>
#include <functional>

// ============================================================
// BriefingPage — 出击页（选关 → 进关卡之间）
// ============================================================
// 全屏压暗 + 居中任务卡：MISSION BRIEFING / 关卡名 / 简报正文 / Back / Continue。
// 键盘 Esc / Enter 由 BriefingState 转成 requestBack() / requestContinue()，
// 与鼠标点击走同一条回调路径，不重复逻辑。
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

    // 要显示哪一关（查 Levels::findLevel 取名字与简报）
    void setLevelId(int levelId) { m_levelId = levelId; }

    // 根据窗口大小重新布局元素
    void layoutForWindow(const sf::RenderWindow& window);

private:
    void refreshTitle();   // 按 m_levelId 刷新标题/正文（找不到该关则留空）

    int m_levelId = -1;

    sf::RectangleShape m_backgroundDim;   // 全屏压暗（下层选关页仍可见）
    TextRender m_label;                   // MISSION BRIEFING
    TextRender m_title;                   // 关卡名
    TextRender m_body;                    // 简报正文
    TextRender m_objLabel;                // OBJECTIVES
    TextRender m_obj[5];                  // 关卡步骤（LevelDef::steps 的显示文字）
    TextRender m_hint;                    // 底部提示
    Button m_continueButton;              // "Continue" → 进入关卡
    Button m_backButton;                  // "Back"     → 返回选关页
    MouseCrosshair m_mouseCrosshair;      // 自绘鼠标

    sf::FloatRect m_cardRect;
    int m_objCount = 0;

    std::function<void()> m_onContinue;
    std::function<void()> m_onBack;
};
