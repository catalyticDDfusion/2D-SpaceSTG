#include "ReactorTelegraph.h"
#include "UiTheme.h"
#include "layout/TelegraphLayout.h"
#include <cmath>
#include <cstring>

using namespace TelegraphLayout;

namespace {
struct SlotDef {
    const char*   label;
    UICommandType cmd;
};
const SlotDef kSlots[4] = {
    {"FLANK",    UICommandType::ReactorCombat},
    {"IDLE",     UICommandType::ReactorStandby},
    {"STARTUP",  UICommandType::ReactorStartup},
    {"SHUTDOWN", UICommandType::ReactorShutdown},
};
constexpr int kSlotCount = 4;
} // namespace

ReactorTelegraphControl::ReactorTelegraphControl()
{
    m_title.setText("REACTOR MODE");
    m_title.setCharacterSize(TITLE_FONT);
    m_title.setLetterSpacing(2.0f);
    m_title.setColor(TITLE);

    m_text.setCharacterSize(ITEM_FONT);
    m_text.setLetterSpacing(1.4f);
    m_text.setColor(TEXT_IDLE);

    m_mark.setSize({MARK_SIZE, MARK_SIZE});
    m_hoverBg.setFillColor(HOVER_BG);
    m_rule.setFillColor(RULE);
}

void ReactorTelegraphControl::bind(const TelemetrySnapshot& snap) {
    if (!snap.reactorMode) return;
    for (int i = 0; i < kSlotCount; ++i) {
        if (std::strcmp(snap.reactorMode, kSlots[i].label) == 0) {
            m_actualSlot = i;
            if (!m_targetSet) m_targetSlot = i;
            return;
        }
    }
}

void ReactorTelegraphControl::update(float dt) {
    m_pulse += dt * 2.2f;
}

float ReactorTelegraphControl::rowCenterY(int slot) const {
    return m_origin.y + TITLE_H + RULE_DY + (static_cast<float>(slot) + 0.5f) * ROW_H;
}

int ReactorTelegraphControl::slotAtPixel(const sf::Vector2f& pixel) const {
    if (pixel.x < m_origin.x || pixel.x > m_origin.x + PANEL_W) return -1;
    const float top = m_origin.y + TITLE_H + RULE_DY;
    const float local = pixel.y - top;
    if (local < 0.f) return -1;
    const int slot = static_cast<int>(local / ROW_H);
    return (slot >= 0 && slot < kSlotCount) ? slot : -1;
}

bool ReactorTelegraphControl::handleAt(const sf::Event& event, sf::Vector2f mouse,
                                       CommandQueue& cmdQueue) {
    if (event.is<sf::Event::MouseMoved>()) {
        m_hover = slotAtPixel(mouse);
        return false;
    }
    if (const auto* mb = event.getIf<sf::Event::MouseButtonPressed>()) {
        if (mb->button != sf::Mouse::Button::Left) return false;
        const int slot = slotAtPixel(mouse);
        if (slot < 0) return false;
        m_targetSlot = slot;
        m_targetSet  = true;
        cmdQueue.push(kSlots[slot].cmd);
        return true;
    }
    return false;
}

bool ReactorTelegraphControl::handleContentEvent(const sf::Event& event, sf::Vector2f mouse,
                                                 CommandQueue& cmdQueue) {
    return handleAt(event, mouse, cmdQueue);
}

bool ReactorTelegraphControl::handleEvent(const sf::Event& event,
                                          const sf::RenderWindow& window,
                                          CommandQueue& cmdQueue) {
    const sf::Vector2f mouse = window.mapPixelToCoords(sf::Mouse::getPosition(window));
    return handleAt(event, mouse, cmdQueue);
}

void ReactorTelegraphControl::layoutAt(sf::Vector2f origin) {
    m_origin = origin;

    m_title.setLeftCentered(
        {m_origin.x + PANEL_W - m_title.getLocalBounds().size.x, m_origin.y + 8.f});
    m_rule.setSize({PANEL_W, 1.f});
    m_rule.setPosition({m_origin.x, m_origin.y + RULE_DY});
}

void ReactorTelegraphControl::layoutForWindow(const sf::RenderWindow& window) {
    const float w = static_cast<float>(window.getSize().x);
    layoutAt(sf::Vector2f(w - RIGHT_MARGIN - PANEL_W, TOP_Y));
}

void ReactorTelegraphControl::drawRow(sf::RenderWindow& window, int slot) {
    const float right = m_origin.x + PANEL_W;
    const float cy = rowCenterY(slot);

    const bool active = (slot == m_actualSlot);
    const bool hovered = (slot == m_hover);
    const bool pending = (slot == m_targetSlot) && m_targetSet && (slot != m_actualSlot);

    if (hovered && !active) {
        m_hoverBg.setSize({PANEL_W, ROW_H - 2.f});
        m_hoverBg.setPosition({m_origin.x, cy - ROW_H * 0.5f + 1.f});
        window.draw(m_hoverBg);
    }

    m_text.setText(kSlots[slot].label);
    m_text.setColor(active ? TEXT_ACTIVE : (hovered ? TEXT_HOVER : TEXT_IDLE));
    const float labelW = m_text.getLocalBounds().size.x;
    m_text.setLeftCentered({right - labelW, cy});
    m_text.draw(window);

    if (active || pending) {
        m_mark.setSize({MARK_SIZE, MARK_SIZE});
        m_mark.setPosition({right - labelW - MARK_GAP - MARK_SIZE, cy - MARK_SIZE * 0.5f});
        if (active) {
            m_mark.setFillColor(MARK_ACTIVE);
            m_mark.setOutlineThickness(0.f);
        } else {
            m_mark.setFillColor(sf::Color::Transparent);
            m_mark.setOutlineThickness(1.f);
            m_mark.setOutlineColor(Palette::alpha(Palette::WHITE, Palette::A_LABEL));
        }
        window.draw(m_mark);
    }
}

void ReactorTelegraphControl::render(sf::RenderWindow& window) {
    m_title.draw(window);
    window.draw(m_rule);

    for (int i = 0; i < kSlotCount; ++i) drawRow(window, i);

    // 实际档的呼吸短线（1×14），贴在整列左侧：提示“当前状态在这里”
    const float cy = rowCenterY(m_actualSlot);
    const float a = 70.f + 70.f * (0.5f + 0.5f * std::sin(m_pulse));
    sf::RectangleShape pulse({1.f, 16.f});
    pulse.setPosition({m_origin.x - 14.f, cy - 8.f});
    pulse.setFillColor(UiTheme::paper(static_cast<std::uint8_t>(a)));
    window.draw(pulse);
}
