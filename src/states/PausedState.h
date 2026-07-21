#pragma once
#include "IGameState.h"
#include "PausePage.h"
#include <functional>

// ============================================================
// PausedState — 暂停浮层状态（透明，覆盖在 PlayingState 上）
// ============================================================
// isTransparent() = true → 下层 PlayingState 继续渲染和更新。
// 包装现有 PausePage，通过回调驱动 StateMachine。
// ============================================================

class PausedState : public IGameState {
public:
    PausedState();

    void handleEvent(const sf::Event& event, sf::RenderWindow& window) override;
    void update(float deltaTime) override;
    void render(sf::RenderWindow& window) override;
    void onEnter() override;
    void onExit() override;

    bool isTransparent() const override { return true; }

    void setOnResume(std::function<void()> cb);
    void setOnReturnToMenu(std::function<void()> cb);

    void layoutForWindow(const sf::RenderWindow& window) { m_pausePage.layoutForWindow(window); }

private:
    PausePage m_pausePage;
    std::function<void()> m_onResume;
    std::function<void()> m_onReturnToMenu;
};
