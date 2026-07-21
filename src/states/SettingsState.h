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

    void setOnBack(std::function<void()> cb) { m_onBack = std::move(cb); }
    void layoutForWindow(const sf::RenderWindow& window);

private:
    sf::Text m_titleText;
    Button   m_backButton;
    sf::RectangleShape m_background;
    std::function<void()> m_onBack;
};
