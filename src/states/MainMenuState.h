#pragma once
#include "IGameState.h"
#include "MainMenuPage.h"
#include <functional>

// ============================================================
// MainMenuState — 主菜单状态
// ============================================================
// 包装现有 MainMenuPage，通过回调驱动 StateMachine 切换。
// ============================================================

class MainMenuState : public IGameState {
public:
    MainMenuState();

    void handleEvent(const sf::Event& event, sf::RenderWindow& window) override;
    void update(float deltaTime) override;
    void render(sf::RenderWindow& window) override;
    void onEnter() override;
    void onExit() override;

    // ---- 回调设置 ----
    void setOnStartGame(std::function<void()> cb)  { m_mainMenu.setOnStartGame(std::move(cb)); }
    void setOnSettings(std::function<void()> cb)    { m_mainMenu.setOnSettings(std::move(cb)); }
    void setOnEditor(std::function<void()> cb)      { m_mainMenu.setOnEditor(std::move(cb)); }
    void setOnExitGame(std::function<void()> cb)    { m_mainMenu.setOnExitGame(std::move(cb)); }

    void setWindow(sf::RenderWindow* w) { m_window = w; }

private:
    MainMenuPage m_mainMenu;
    sf::RenderWindow* m_window = nullptr;
};
