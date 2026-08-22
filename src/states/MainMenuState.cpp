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
    window.setView(window.getDefaultView());
    m_mainMenu.render(window);
}
