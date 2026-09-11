#include "EditorMenuState.h"

EditorMenuState::EditorMenuState() = default;

void EditorMenuState::setOnBack(std::function<void()> cb) {
    m_onBack = std::move(cb);
    m_page.setOnBack([this]() {
        if (m_onBack) m_onBack();
    });
}

void EditorMenuState::onEnter() {
    if (m_window) m_page.layoutForWindow(*m_window);
    m_page.onEnter();
}

void EditorMenuState::onExit() {
    m_page.onExit();
}

void EditorMenuState::handleEvent(const sf::Event& event, sf::RenderWindow& window) {
    // Esc → 返回主页（上一层）
    if (const auto* kp = event.getIf<sf::Event::KeyPressed>()) {
        if (kp->code == sf::Keyboard::Key::Escape) {
            if (m_onBack) m_onBack();
            return;
        }
    }
    if (event.is<sf::Event::Resized>()) m_page.layoutForWindow(window);
    m_page.handleEvent(event, window);
}

void EditorMenuState::update(float deltaTime) {
    m_page.update(deltaTime);
}

void EditorMenuState::render(sf::RenderWindow& window) {
    // getDefaultView() 锁定在初始尺寸不会随窗口缩放，需按当前窗口尺寸重建全窗视图
    sf::Vector2u sz = window.getSize();
    window.setView(sf::View(sf::FloatRect({0.f, 0.f},
                                          {static_cast<float>(sz.x), static_cast<float>(sz.y)})));
    m_page.render(window);
}
