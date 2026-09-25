#pragma once
#include "IGameState.h"
#include "../ui/BriefingPage.h"
#include <functional>

// ============================================================
// BriefingState — 出击页状态（浮层，压在关卡选择页之上）
// ============================================================
// 进游戏前的配置宿主：Continue / Enter 进入关卡，Back / Esc 回选关页。
// isTransparent() = true → 下层选关页继续渲染（本页自带压暗）；
// update 只走栈顶 ⇒ 转盘在本页期间静止，返回后原样恢复。
// ============================================================
class BriefingState : public IGameState {
public:
    BriefingState();

    void handleEvent(const sf::Event& event, sf::RenderWindow& window) override;
    void update(float deltaTime) override;
    void render(sf::RenderWindow& window) override;
    void onEnter() override;
    void onExit() override;

    bool isTransparent() const override { return true; }

    // ---- 回调设置 ----
    void setOnContinue(std::function<void()> cb);
    void setOnBack(std::function<void()> cb);

    // 要展示的关卡（= 选关页选中项）
    void setLevelId(int levelId) { m_page.setLevelId(levelId); }

    void setWindow(sf::RenderWindow* w) { m_window = w; }

private:
    BriefingPage m_page;
    sf::RenderWindow* m_window = nullptr;

    std::function<void()> m_onContinue;
    std::function<void()> m_onBack;
};
