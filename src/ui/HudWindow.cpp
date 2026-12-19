#include "HudWindow.h"
#include "UiTheme.h"
#include "layout/DefaultLayout.h"
#include "core/audio/UiSound.h"

using namespace HUDLayout;

namespace {
constexpr float kPad = HUD_WINDOW_PAD;   // 框相对内容的外扩（与 refreshWindowBases 共用）
} // namespace

HudWindow::HudWindow(const sf::FloatRect& contentBase)
    : m_base(contentBase)
{
    m_titleText.setCharacterSize(HUD_TITLE_FONT);
    m_titleText.setLetterSpacing(1.35f);
    m_titleText.setColor(HUD_TITLE_TEXT);
}

// ── 几何 ──

sf::FloatRect HudWindow::boxRect() const {
    const float openH = m_base.size.y + kPad * 2.f + HUD_TITLE_H;
    const float h = openH * (1.f - m_foldT) + HUD_TITLE_H * m_foldT;
    return sf::FloatRect(
        {m_base.position.x - kPad,
         m_base.position.y - kPad - HUD_TITLE_H},
        {m_base.size.x + kPad * 2.f, h});
}

sf::FloatRect HudWindow::titleBarRect() const {
    const sf::FloatRect b = boxRect();
    return sf::FloatRect(b.position, {b.size.x, HUD_TITLE_H});
}

sf::FloatRect HudWindow::arrowRect() const {
    const sf::FloatRect tb = titleBarRect();
    return sf::FloatRect(
        {tb.position.x + tb.size.x - HUD_ARROW_MARGIN - HUD_ARROW_W,
         tb.position.y + (tb.size.y - HUD_ARROW_H) * 0.5f},
        {HUD_ARROW_W, HUD_ARROW_H});
}

void HudWindow::update(float dt) {
    const float target = m_collapsed ? 1.f : 0.f;
    const float step = (HUD_FOLD_SECONDS > 0.f) ? dt / HUD_FOLD_SECONDS : 1.f;
    if (m_foldT < target)
        m_foldT = std::min(target, m_foldT + step);
    else
        m_foldT = std::max(target, m_foldT - step);
}

bool HudWindow::handleEvent(const sf::Event& event, const sf::RenderWindow& window) {
    const sf::Vector2i mp = sf::Mouse::getPosition(window);
    const sf::Vector2f mouse(static_cast<float>(mp.x), static_cast<float>(mp.y));

    if (m_contentSink && m_foldT < 0.5f && m_contentSink(event, mouse))
        return true;

    if (const auto* mb = event.getIf<sf::Event::MouseButtonPressed>()) {
        if (mb->button == sf::Mouse::Button::Left) {
            if (arrowRect().contains(mouse)) {
                UiSound::playClick();
                m_collapsed = !m_collapsed;
                return true;
            }
        }
    }
    return false;
}

void HudWindow::render(sf::RenderWindow& window) {
    const sf::FloatRect box = boxRect();

    // 卡片底 + 1px 描边：与菜单页完全同一套外观
    UiTheme::drawPanel(window, box, HUD_BOX, PANEL_LINE, 1.f);

    // 内容：viewport 裁剪到框内 + 平移 view（内容位置不动，整块随拖动位移）
    const sf::Vector2u ws = window.getSize();
    if (box.size.x > 0.f && box.size.y > 0.f && ws.x > 0 && ws.y > 0) {
        const sf::View saved = window.getView();
        const sf::Vector2f winSize(static_cast<float>(ws.x), static_cast<float>(ws.y));
        sf::View v = saved;
        v.setViewport(sf::FloatRect(
            {box.position.x / winSize.x, box.position.y / winSize.y},
            {box.size.x / winSize.x, box.size.y / winSize.y}));
        v.setSize(box.size);
        v.setCenter(box.position + box.size * 0.5f);
        window.setView(v);
        m_panel.render(window);
        window.setView(saved);
    }

    const sf::FloatRect tb = titleBarRect();
    m_titleText.setText(m_title);
    m_titleText.setLeftCentered(
        {tb.position.x + HUD_TITLE_TEXT_DX, tb.position.y + tb.size.y * 0.5f});
    m_titleText.draw(window);
    UiTheme::drawHLine(window, box.position.x + HUD_WINDOW_PAD,
                       box.position.x + box.size.x - HUD_WINDOW_PAD,
                       tb.position.y + tb.size.y - 1.f, PANEL_RULE, 1.f);

    const sf::FloatRect ar = arrowRect();
    const float cx = ar.position.x + ar.size.x * 0.5f;
    const float cy = ar.position.y + ar.size.y * 0.5f;
    const float s = 3.6f;
    sf::VertexArray chevron(sf::PrimitiveType::Lines);
    if (m_foldT < 0.5f) {
        chevron.append(sf::Vertex{{cx - s, cy - s * 0.45f}, HUD_ARROW});
        chevron.append(sf::Vertex{{cx, cy + s * 0.55f}, HUD_ARROW});
        chevron.append(sf::Vertex{{cx, cy + s * 0.55f}, HUD_ARROW});
        chevron.append(sf::Vertex{{cx + s, cy - s * 0.45f}, HUD_ARROW});
    } else {
        chevron.append(sf::Vertex{{cx - s * 0.45f, cy - s}, HUD_ARROW});
        chevron.append(sf::Vertex{{cx + s * 0.55f, cy}, HUD_ARROW});
        chevron.append(sf::Vertex{{cx + s * 0.55f, cy}, HUD_ARROW});
        chevron.append(sf::Vertex{{cx - s * 0.45f, cy + s}, HUD_ARROW});
    }
    window.draw(chevron);

}
