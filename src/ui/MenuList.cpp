#include "MenuList.h"
#include "UiTheme.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {

constexpr float kRowGap     = 6.f;   // 高亮块上下留白（行高内）
constexpr float kIndexX     = 18.f;  // 序号距行左缘
constexpr float kLabelX     = 64.f;  // 菜单名距行左缘（有序号时）
constexpr float kLabelXNoIdx = 30.f; // 无序号时的菜单名偏移（保留一点内侧留白）
constexpr float kArrowX     = 26.f;  // 右侧菱形距行右缘

sf::Color lerpColor(const sf::Color& a, const sf::Color& b, float t) {
    t = std::clamp(t, 0.f, 1.f);
    const auto mix = [t](std::uint8_t x, std::uint8_t y) {
        return static_cast<std::uint8_t>(static_cast<float>(x) +
                                         (static_cast<float>(y) - static_cast<float>(x)) * t);
    };
    return sf::Color(mix(a.r, b.r), mix(a.g, b.g), mix(a.b, b.b), mix(a.a, b.a));
}

} // namespace

void MenuList::addItem(const std::string& label, std::function<void()> callback) {
    Item item;
    item.label = label;
    item.onActivate = std::move(callback);
    m_items.push_back(std::move(item));
    layoutItems();
}

void MenuList::clear() {
    m_items.clear();
    m_selected = 0;
    m_hlInit = false;
}

void MenuList::setSelected(int index) {
    if (m_items.empty()) return;
    m_selected = std::clamp(index, 0, static_cast<int>(m_items.size()) - 1);
}

void MenuList::step(int delta) {
    setSelected(m_selected + delta);
}

void MenuList::setGeometry(const sf::Vector2f& origin, float width, float rowHeight) {
    m_origin = origin;
    m_width = width;
    m_rowHeight = std::max(rowHeight, 24.f);
    layoutItems();
}

void MenuList::setTextSizes(unsigned labelSize, unsigned indexSize) {
    m_labelSize = labelSize;
    m_indexSize = indexSize;
    layoutItems();
}

// 只在增删项 / 改字号时跑一次：把每行文字的内容、字号、字距定下来。
void MenuList::layoutItems() {
    for (int i = 0; i < static_cast<int>(m_items.size()); ++i) {
        Item& it = m_items[static_cast<std::size_t>(i)];
        it.text.setText(it.label);
        it.text.setCharacterSize(m_labelSize);
        it.text.setLetterSpacing(1.04f);

        char buf[8];
        std::snprintf(buf, sizeof(buf), "%02d", i + 1);
        it.index.setText(buf);
        it.index.setCharacterSize(m_indexSize);
        it.index.setLetterSpacing(1.35f);
    }
    m_hlInit = false;   // 行高/字号变了 → 高亮直接落位，不播旧动画
    m_highlight.setSize({m_width, std::max(m_rowHeight - kRowGap, 8.f)});
    m_arrow.setSize({7.f, 7.f});
    m_arrow.setOrigin({3.5f, 3.5f});
    m_arrow.setRotation(sf::degrees(45.f));
}

int MenuList::hitTest(const sf::Vector2f& point) const {
    if (m_items.empty()) return -1;
    if (point.x < m_origin.x || point.x > m_origin.x + m_width) return -1;
    const float local = point.y - m_origin.y;
    if (local < 0.f) return -1;
    const int i = static_cast<int>(local / m_rowHeight);
    return (i >= 0 && i < static_cast<int>(m_items.size())) ? i : -1;
}

void MenuList::activate(int index) {
    if (index < 0 || index >= static_cast<int>(m_items.size())) return;
    auto callback = m_items[static_cast<std::size_t>(index)].onActivate;   // 回调可能切状态
    if (callback) callback();
}

void MenuList::update(float dt) {
    if (m_items.empty()) return;
    const float target = m_origin.y + static_cast<float>(m_selected) * m_rowHeight;
    if (!m_hlInit) {
        m_hlY = target;
        m_hlInit = true;
        return;
    }
    const float k = 1.f - std::exp(-18.f * std::max(dt, 0.f));
    m_hlY += (target - m_hlY) * k;
    if (std::abs(target - m_hlY) < 0.25f) m_hlY = target;
}

void MenuList::handleEvent(const sf::Event& event, const sf::RenderWindow& window) {
    if (m_items.empty()) return;

    if (const auto* kp = event.getIf<sf::Event::KeyPressed>()) {
        switch (kp->code) {
        case sf::Keyboard::Key::Up:
            if (!m_upHeld) { step(-1); m_upHeld = true; }
            break;
        case sf::Keyboard::Key::Down:
            if (!m_downHeld) { step(+1); m_downHeld = true; }
            break;
        case sf::Keyboard::Key::Enter:
        case sf::Keyboard::Key::Space:
            if (!m_enterHeld) { activate(m_selected); m_enterHeld = true; }
            break;
        default:
            break;
        }
        return;
    }
    if (const auto* kr = event.getIf<sf::Event::KeyReleased>()) {
        switch (kr->code) {
        case sf::Keyboard::Key::Up:    m_upHeld = false; break;
        case sf::Keyboard::Key::Down:  m_downHeld = false; break;
        case sf::Keyboard::Key::Enter:
        case sf::Keyboard::Key::Space: m_enterHeld = false; break;
        default: break;
        }
        return;
    }
    if (const auto* mw = event.getIf<sf::Event::MouseWheelScrolled>()) {
        if (mw->wheel == sf::Mouse::Wheel::Vertical && mw->delta != 0.f)
            step(mw->delta > 0.f ? -1 : +1);
        return;
    }

    const sf::Vector2i pixel = sf::Mouse::getPosition(window);
    const sf::Vector2f mouse = window.mapPixelToCoords(pixel);
    const int hit = hitTest(mouse);

    if (event.is<sf::Event::MouseMoved>()) {
        if (hit >= 0 && hit != m_selected) m_selected = hit;   // 悬停即选中
    } else if (const auto* mb = event.getIf<sf::Event::MouseButtonPressed>()) {
        if (mb->button == sf::Mouse::Button::Left && hit >= 0) {
            m_selected = hit;
            activate(hit);
        }
    }
}

void MenuList::render(sf::RenderWindow& window) {
    if (m_items.empty()) return;

    // ── 高亮块（纸白实底）：先画底，文字叠在上面 ──
    const sf::Vector2f hlTop(m_origin.x, m_hlY + kRowGap * 0.5f);
    m_highlight.setPosition(hlTop);
    m_highlight.setFillColor(UiTheme::paper(236));
    window.draw(m_highlight);

    const float hlCenterY = hlTop.y + m_highlight.getSize().y * 0.5f;

    for (int i = 0; i < static_cast<int>(m_items.size()); ++i) {
        Item& it = m_items[static_cast<std::size_t>(i)];
        const float rowCenterY = m_origin.y + (static_cast<float>(i) + 0.5f) * m_rowHeight;

        // 文字颜色随高亮滑块的接近程度连续过渡：滑块压到哪行，哪行反黑
        const float d = std::abs(rowCenterY - hlCenterY);
        const float k = std::clamp(1.f - d / (m_rowHeight * 0.55f), 0.f, 1.f);

        const sf::Color labelCol = lerpColor(UiTheme::paper(150), UiTheme::ink(240), k);
        const sf::Color indexCol = lerpColor(UiTheme::paper(84), UiTheme::ink(150), k);

        if (m_showIndex) {
            it.index.setColor(indexCol);
            it.index.setLeftCentered({m_origin.x + kIndexX, rowCenterY});
            it.index.draw(window);
        }

        it.text.setColor(labelCol);
        it.text.setLeftCentered({m_origin.x + (m_showIndex ? kLabelX : kLabelXNoIdx), rowCenterY});
        it.text.draw(window);

        if (k > 0.02f) {
            m_arrow.setPosition({m_origin.x + m_width - kArrowX, rowCenterY});
            m_arrow.setFillColor(UiTheme::ink(static_cast<std::uint8_t>(180.f * k)));
            window.draw(m_arrow);
        }
    }
}
