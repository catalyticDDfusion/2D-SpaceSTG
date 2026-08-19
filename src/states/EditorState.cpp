#include "EditorState.h"

// ============================================================
// 全部实现下沉到 EditorSession（src/editor/）；这里只转发状态机接口。
// ============================================================

EditorState::EditorState() = default;

void EditorState::handleEvent(const sf::Event& event, sf::RenderWindow& window) {
    m_session.handleEvent(event, window);
}

void EditorState::update(float deltaTime) {
    m_session.update(deltaTime);
}

void EditorState::render(sf::RenderWindow& window) {
    m_session.render(window);
}

void EditorState::onEnter() {
}

void EditorState::onExit() {
}

void EditorState::layoutForWindow(const sf::RenderWindow& window) {
    m_session.layoutForWindow(window);
}
