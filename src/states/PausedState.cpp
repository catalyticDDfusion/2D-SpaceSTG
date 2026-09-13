#include "PausedState.h"
#include "../world/music.h"

PausedState::PausedState() = default;

void PausedState::setOnResume(std::function<void()> cb) {
    m_onResume = std::move(cb);
    m_pausePage.setOnResume([this]() { if (m_onResume) m_onResume(); });
}

void PausedState::setOnReturnToMenu(std::function<void()> cb) {
    m_onReturnToMenu = std::move(cb);
    m_pausePage.setOnReturnToMenu([this]() { if (m_onReturnToMenu) m_onReturnToMenu(); });
}

void PausedState::onEnter() {
    m_pausePage.onEnter();
}

void PausedState::onExit() {
    m_pausePage.onExit();
    MusicPlayer::getInstance().resume();
}

void PausedState::handleEvent(const sf::Event& event, sf::RenderWindow& window) {
    // Esc → 恢复（走 PausePage 的平滑飞出，动画结束后才真正 pop）
    if (event.is<sf::Event::KeyPressed>()) {
        const auto& key = event.getIf<sf::Event::KeyPressed>();
        if (key->code == sf::Keyboard::Key::Escape) {
            m_pausePage.requestResume();
            return;
        }
    }
    if (event.is<sf::Event::Resized>()) m_pausePage.layoutForWindow(window);
    m_pausePage.handleEvent(event, window);
}

void PausedState::update(float deltaTime) {
    m_pausePage.update(deltaTime);
}

void PausedState::render(sf::RenderWindow& window) {
    sf::Vector2u sz = window.getSize();
    window.setView(sf::View(sf::FloatRect({0.f, 0.f},
                                          {static_cast<float>(sz.x), static_cast<float>(sz.y)})));
    m_pausePage.render(window);
}
