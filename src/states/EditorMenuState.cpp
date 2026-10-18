#include "EditorMenuState.h"
#include "UiTheme.h"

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
    // 与主菜单 / 选关同一套逻辑画布（否则会以 1× 画在窗口左上角）
    window.setView(UiTheme::canvasView(window));
    m_page.render(window);
}
