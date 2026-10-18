#include "EditorMenuPage.h"
#include "UiTheme.h"
#include <algorithm>

EditorMenuPage::EditorMenuPage()
{
    m_menu.addItem("SHIP EDITOR",   [this]() { if (onShip)   onShip(); });
    m_menu.addItem("MODULE EDITOR", [this]() { if (onModule) onModule(); });
    m_menu.addItem("RETURN",        [this]() { if (onBack)   onBack(); });
    m_menu.setTextSizes(30, 12);

    m_title.setText("EDITOR");
    m_title.setCharacterSize(64);
    m_title.setLetterSpacing(1.06f);
    m_title.setColor(UiTheme::paper(240));

    m_subtitle.setText("SHIP  /  MODULE   AUTHORING");
    m_subtitle.setCharacterSize(12);
    m_subtitle.setLetterSpacing(1.9f);
    m_subtitle.setColor(UiTheme::paper(108));

    m_hint.setText("↑ ↓   SELECT          ENTER   OPEN          ESC   BACK");
    m_hint.setCharacterSize(12);
    m_hint.setLetterSpacing(1.25f);
    m_hint.setColor(UiTheme::paper(92));
}

void EditorMenuPage::setOnShip(std::function<void()> callback) { onShip = std::move(callback); }
void EditorMenuPage::setOnModule(std::function<void()> callback) { onModule = std::move(callback); }
void EditorMenuPage::setOnBack(std::function<void()> callback) { onBack = std::move(callback); }

void EditorMenuPage::layoutForWindow(const sf::RenderWindow& window) {
    const sf::Vector2f ws = UiTheme::canvasSize(window);
    const float w = ws.x;
    const float h = ws.y;

    const float leftX = UiTheme::MARGIN_X;
    const float titleY = h * 0.24f;
    m_title.setLeftCentered({leftX, titleY});
    m_subtitle.setLeftCentered({leftX + 2.f, titleY + 58.f});

    const float rowH = 66.f;
    const float firstCenter = h * 0.47f;
    const float menuW = std::clamp(w * 0.28f, 380.f, 480.f);
    m_menu.setGeometry({leftX, firstCenter - rowH * 0.5f}, menuW, rowH);
    m_hint.setLeftCentered({leftX + 2.f, h - 46.f});
}

void EditorMenuPage::handleEvent(const sf::Event& event, sf::RenderWindow& window) {
    m_menu.handleEvent(event, window);
}

void EditorMenuPage::update(float deltaTime) {
    m_menu.update(deltaTime);
}

void EditorMenuPage::render(sf::RenderWindow& window) {
    UiTheme::drawBackdrop(window, true);
    const sf::Vector2f ws = UiTheme::canvasSize(window);
    const float h = ws.y;

    m_title.draw(window);
    m_subtitle.draw(window);
    UiTheme::drawHLine(window, UiTheme::MARGIN_X, UiTheme::MARGIN_X + 420.f,
                       h * 0.24f + 84.f, UiTheme::paper(42), 1.f);

    m_menu.render(window);
    m_hint.draw(window);
    UiTheme::drawCornerMarksIn(window, ws, 28.f, 22.f, UiTheme::paper(42), 1.f);
    mouseCrosshair.drawAt(window, 1.f);
}

void EditorMenuPage::onEnter() {
    m_menu.setSelected(0);
}

void EditorMenuPage::onExit() {
}
