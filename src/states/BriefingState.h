#pragma once
#include "IGameState.h"
#include "../ui/BriefingPage.h"
#include <functional>

// ============================================================
// BriefingState — 出击简报状态（浮层，压在关卡选择页之上）
// ============================================================
// isTransparent() = true → 下层关卡选择页继续【渲染】（本页自带压暗），
// 但 update 只走栈顶 ⇒ 选关转盘在简报页期间静止，返回后原样恢复。
// 包装 BriefingPage，通过回调驱动 StateMachine：
//   - Continue / Enter → onContinue（由 Game 接去清栈进 Playing）
//   - Back / Esc       → onBack（pop 回关卡选择页）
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
