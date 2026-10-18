#include "PausePage.h"
#include "UiTheme.h"
#include "UiMath.h"           // ui::easeOutCubic
#include <algorithm>

namespace {
constexpr float kPanelW      = 460.f;
constexpr float kPanelH      = 372.f;
constexpr float kPanelPad    = 40.f;
constexpr float kIntroSec    = 0.22f;
constexpr float kOutroSec    = 0.16f;
constexpr float kSlidePx     = 26.f;
constexpr std::uint8_t kDimAlpha = 190;
} // namespace

PausePage::PausePage() {
    m_menu.addItem("RESUME", [this]() {
        beginExit([this]() { if (onResume) onResume(); });
    });
    m_menu.addItem("RETURN TO MENU", [this]() {
        beginExit([this]() { if (onReturnToMenu) onReturnToMenu(); });
    });
    m_menu.setTextSizes(28, 12);

    m_title.setText("PAUSED");
    m_title.setCharacterSize(48);
    m_title.setLetterSpacing(1.12f);
    m_title.setColor(UiTheme::paper(240));

    m_subtitle.setText("SIMULATION SUSPENDED");
    m_subtitle.setCharacterSize(10);
    m_subtitle.setLetterSpacing(2.0f);
    m_subtitle.setColor(UiTheme::paper(100));

    m_hint.setText("ESC   RESUME          ENTER   CONFIRM");
    m_hint.setCharacterSize(11);
    m_hint.setLetterSpacing(1.4f);
    m_hint.setColor(UiTheme::paper(86));

    m_overlay.setFillColor(sf::Color(0, 0, 0, 0));
}

void PausePage::setOnResume(std::function<void()> callback) { onResume = std::move(callback); }

void PausePage::setOnReturnToMenu(std::function<void()> callback) {
    onReturnToMenu = std::move(callback);
}

void PausePage::onEnter() {
    m_introT = 0.f;
    m_outro = false;
    m_outroT = 0.f;
    m_pendingAction = nullptr;
    m_menu.setSelected(0);
}

void PausePage::onExit() {}

void PausePage::layoutForWindow(const sf::RenderWindow& window) {
    const sf::Vector2f ws = UiTheme::canvasSize(window);
    const float w = ws.x;
    const float h = ws.y;

    m_overlay.setSize({w, h});
    m_overlay.setPosition({0.f, 0.f});

    const float pw = std::min(kPanelW, w - 80.f);
    const float ph = std::min(kPanelH, h - 80.f);
    m_panelRect = sf::FloatRect({(w - pw) * 0.5f, (h - ph) * 0.5f}, {pw, ph});

    m_title.setLeftCentered({m_panelRect.position.x + kPanelPad, m_panelRect.position.y + 62.f});
    m_subtitle.setLeftCentered({m_panelRect.position.x + kPanelPad + 2.f,
                                m_panelRect.position.y + 104.f});

    const float rowH = 62.f;
    const float firstCenter = m_panelRect.position.y + 204.f;
    m_menu.setGeometry({m_panelRect.position.x + kPanelPad, firstCenter - rowH * 0.5f},
                       pw - kPanelPad * 2.f, rowH);

    m_hint.setLeftCentered({m_panelRect.position.x + kPanelPad,
                            m_panelRect.position.y + ph - 30.f});
}

void PausePage::beginExit(std::function<void()> action) {
    if (m_outro) return;
    m_outro = true;
    m_outroT = 0.f;
    m_pendingAction = std::move(action);
}

void PausePage::requestResume() {
    m_menu.setSelected(0);
    beginExit([this]() { if (onResume) onResume(); });
}

void PausePage::handleEvent(const sf::Event& event, sf::RenderWindow& window) {
    if (m_outro) return;
    if (m_introT < 0.9f) return;   // 入场动画期间不响应，避免命中区与画面错位
    m_menu.handleEvent(event, window);
}

void PausePage::update(float deltaTime) {
    if (m_outro) {
        m_outroT = std::min(1.f, m_outroT + deltaTime / kOutroSec);
        if (m_outroT >= 1.f) {
            auto action = std::move(m_pendingAction);
            m_pendingAction = nullptr;
            if (action) action();   // 可能销毁本状态
        }
        return;
    }
    m_introT = std::min(1.f, m_introT + deltaTime / kIntroSec);
    m_menu.update(deltaTime);
}

void PausePage::drawPanel(sf::RenderWindow& window) {
    const sf::FloatRect& r = m_panelRect;
    UiTheme::drawPanel(window, r, sf::Color(9, 10, 13, 238), UiTheme::paper(48), 1.f);
    UiTheme::drawVLine(window, r.position.x + 1.f, r.position.y, r.position.y + r.size.y,
                       UiTheme::paper(200), 2.f);

    m_title.draw(window);
    m_subtitle.draw(window);
    UiTheme::drawHLine(window, r.position.x + kPanelPad, r.position.x + r.size.x - kPanelPad,
                       r.position.y + 132.f, UiTheme::paper(38), 1.f);
    m_menu.render(window);
    m_hint.draw(window);
}

void PausePage::render(sf::RenderWindow& window) {
    // 遮罩：入场淡到 kDimAlpha，退场淡回 0
    const float in = ui::easeOutCubic(m_introT);
    const float out = ui::easeOutCubic(m_outroT);
    const float dim = (m_outro ? (1.f - out) : in) * static_cast<float>(kDimAlpha);
    m_overlay.setFillColor(sf::Color(0, 0, 0, static_cast<std::uint8_t>(dim)));
    window.draw(m_overlay);

    // 内容整体下沉 kSlidePx：入场从下方滑到位，退场反向离开
    const float slip = m_outro ? out * kSlidePx : (1.f - in) * kSlidePx;
    sf::View shifted = window.getView();
    shifted.move({0.f, slip});

    const sf::View saved = window.getView();
    window.setView(shifted);
    drawPanel(window);
    window.setView(saved);

    m_mouseCrosshair.drawAt(window, 1.f);
}
