#include "LevelSelectState.h"
#include "UiTheme.h"

LevelSelectState::LevelSelectState() = default;

void LevelSelectState::setOnBack(std::function<void()> cb) {
    m_onBack = std::move(cb);
    m_page.setOnBack([this]() {
        if (m_onBack) m_onBack();
    });
}

void LevelSelectState::onEnter() {
    if (m_window) m_page.layoutForWindow(*m_window);
    m_page.onEnter();
}

void LevelSelectState::onExit() {
    m_page.onExit();
}

void LevelSelectState::handleEvent(const sf::Event& event, sf::RenderWindow& window) {
    // Esc → 返回主菜单（上一层）
    if (event.is<sf::Event::KeyPressed>()) {
        const auto& key = event.getIf<sf::Event::KeyPressed>();
        if (key->code == sf::Keyboard::Key::Escape) {
            if (m_onBack) m_onBack();
            return;
        }
    }
    if (event.is<sf::Event::Resized>()) m_page.layoutForWindow(window);
    m_page.handleEvent(event, window);
}

void LevelSelectState::update(float deltaTime) {
    m_page.update(deltaTime);
}

void LevelSelectState::render(sf::RenderWindow& window) {
    window.setView(UiTheme::canvasView(window));
    m_page.render(window);
}
