#include "MainMenuState.h"
#include "UiTheme.h"

MainMenuState::MainMenuState() = default;

void MainMenuState::onEnter() {
    if (m_window) m_mainMenu.layoutForWindow(*m_window);
    m_mainMenu.onEnter();
}

void MainMenuState::onExit() {
    m_mainMenu.onExit();
}

void MainMenuState::handleEvent(const sf::Event& event, sf::RenderWindow& window) {
    if (event.is<sf::Event::Resized>()) m_mainMenu.layoutForWindow(window);
    m_mainMenu.handleEvent(event, window);
}

void MainMenuState::update(float deltaTime) {
    m_mainMenu.update(deltaTime);
}

void MainMenuState::render(sf::RenderWindow& window) {
    // 菜单页统一走 1707×1067 逻辑画布：整页随窗口等比放大（高 DPI 下不会缩成一小团）
    window.setView(UiTheme::canvasView(window));
    m_mainMenu.render(window);
}
