#include "LevelSelectState.h"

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
    // getDefaultView() 锁定在初始尺寸(1600x1200)不会随窗口缩放，需按当前窗口尺寸重建全窗视图
    sf::Vector2u sz = window.getSize();
    window.setView(sf::View(sf::FloatRect({0.f, 0.f},
                                          {static_cast<float>(sz.x), static_cast<float>(sz.y)})));
    m_page.render(window);
}
