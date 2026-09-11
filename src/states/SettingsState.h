#pragma once
#include "IGameState.h"
#include "Widget.h"
#include <functional>

// ============================================================
// SettingsState — 设置页面（占位，未来扩展）
// ============================================================

class SettingsState : public IGameState {
public:
    SettingsState();

    void handleEvent(const sf::Event& event, sf::RenderWindow& window) override;
    void update(float deltaTime) override;
    void render(sf::RenderWindow& window) override;
    void onEnter() override;
    void onExit() override;

    // 透明状态：覆盖在下层之上，下层继续渲染（back 时 pop 恢复）
    bool isTransparent() const override { return true; }

    void setOnBack(std::function<void()> cb) { m_onBack = std::move(cb); }
    void layoutForWindow(const sf::RenderWindow& window);

private:
    TextRender m_titleText;
    Button   m_backButton;
    sf::RectangleShape m_background;
    std::function<void()> m_onBack;
};
