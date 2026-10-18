#include "BriefingState.h"
#include "UiTheme.h"

BriefingState::BriefingState() = default;

void BriefingState::setOnContinue(std::function<void()> cb) {
    m_onContinue = std::move(cb);
    m_page.setOnContinue([this]() {
        if (m_onContinue) m_onContinue();
    });
}

void BriefingState::setOnBack(std::function<void()> cb) {
    m_onBack = std::move(cb);
    m_page.setOnBack([this]() {
        if (m_onBack) m_onBack();
    });
}

void BriefingState::onEnter() {
    if (m_window) m_page.layoutForWindow(*m_window);
    m_page.onEnter();   // 刷新标题（关卡名）
}

void BriefingState::onExit() {
    m_page.onExit();
}

void BriefingState::handleEvent(const sf::Event& event, sf::RenderWindow& window) {
    // Esc → 返回关卡选择页；Enter → 进入关卡（两者都与点击按钮同一路径）
    if (event.is<sf::Event::KeyPressed>()) {
        const auto& key = event.getIf<sf::Event::KeyPressed>();
        if (key->code == sf::Keyboard::Key::Escape) {
            m_page.requestBack();
            return;
        }
        if (key->code == sf::Keyboard::Key::Enter) {
            m_page.requestContinue();
            return;
        }
    }
    if (event.is<sf::Event::Resized>()) m_page.layoutForWindow(window);
    m_page.handleEvent(event, window);
}

void BriefingState::update(float deltaTime) {
    m_page.update(deltaTime);
}

void BriefingState::render(sf::RenderWindow& window) {
    window.setView(UiTheme::canvasView(window));
    m_page.render(window);
}
