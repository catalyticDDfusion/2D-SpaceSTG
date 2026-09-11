#include "SettingsState.h"
#include "Utility.h"

SettingsState::SettingsState()
{
    m_titleText.setText("Settings");
    m_titleText.setCharacterSize(48);
    m_titleText.setColor(sf::Color::White);

    m_backButton.setText("Back");
    m_backButton.setSize(sf::Vector2f(160.f, 50.f));

    m_background.setFillColor(sf::Color(20, 20, 40, 255));
}

void SettingsState::onEnter() {
}

void SettingsState::onExit() {
}

void SettingsState::handleEvent(const sf::Event& event, sf::RenderWindow& window) {
    m_backButton.handleEvent(event, window);
}

void SettingsState::update(float deltaTime) {
    (void)deltaTime;
}

void SettingsState::render(sf::RenderWindow& window) {
    sf::Vector2u sz = window.getSize();
    window.setView(sf::View(sf::FloatRect({0.f, 0.f},
                                          {static_cast<float>(sz.x), static_cast<float>(sz.y)})));
    window.draw(m_background);
    m_titleText.draw(window);
    m_backButton.render(window);
}

void SettingsState::layoutForWindow(const sf::RenderWindow& window) {
    sf::Vector2u sz = window.getSize();
    m_background.setSize(sf::Vector2f(static_cast<float>(sz.x), static_cast<float>(sz.y)));

    m_titleText.setPosition(sf::Vector2f(static_cast<float>(sz.x) / 2.f - 100.f, 100.f));

    m_backButton.setPosition(sf::Vector2f(50.f, static_cast<float>(sz.y) - 80.f));

    m_backButton.setCallback([this]() {
        if (m_onBack) m_onBack();
    });
}
