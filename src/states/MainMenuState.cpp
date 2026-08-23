#include "MainMenuState.h"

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
    // getDefaultView() 锁定在初始尺寸(1600x1200)不会随窗口缩放，需按当前窗口尺寸重建全窗视图
    sf::Vector2u sz = window.getSize();
    window.setView(sf::View(sf::FloatRect({0.f, 0.f},
                                          {static_cast<float>(sz.x), static_cast<float>(sz.y)})));
    m_mainMenu.render(window);
}
