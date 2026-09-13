#include "PausePage.h"
#include "Utility.h"
#include <algorithm>
#include <cmath>

namespace PL = PauseLayout;

namespace {
constexpr float kPI = 3.14159265f;
constexpr float kSQRT2 = 1.41421356f;

sf::Vector2f dirDeg(float deg) {
    const float r = deg * kPI / 180.f;
    return {std::cos(r), std::sin(r)};
}
}  // namespace

// ============================================================
// 构造
// ============================================================

PausePage::PausePage()
    : m_text(getSharedFont(), "", PL::ITEM_SIZE)
{
    m_items.push_back({"Resume",         [this]() { if (onResume) onResume(); }});
    m_items.push_back({"Return to Menu", [this]() { if (onReturnToMenu) onReturnToMenu(); }});

    m_grayOverlay.setFillColor(PL::OVERLAY);

    m_wedgeOuter.setPointCount(3);
    m_wedgeOuter.setFillColor(PL::WEDGE_OUTER);
    m_wedgeInner.setPointCount(3);
    m_wedgeInner.setFillColor(PL::WEDGE_INNER);
}

// ============================================================
// 回调 / 生命周期
// ============================================================

void PausePage::setOnResume(std::function<void()> callback) {
    onResume = std::move(callback);
}

void PausePage::setOnReturnToMenu(std::function<void()> callback) {
    onReturnToMenu = std::move(callback);
}

void PausePage::onEnter() {}
void PausePage::onExit()  {}

// ============================================================
// 布局
// ============================================================

void PausePage::layoutForWindow(const sf::RenderWindow& window) {
    m_window = &window;
    const sf::Vector2u ws = window.getSize();
    const float w = static_cast<float>(ws.x);
    const float h = static_cast<float>(ws.y);

    m_grayOverlay.setSize({w, h});
    m_grayOverlay.setPosition({0.f, 0.f});

    // 斜向 + 角点（右下 "/"，左下 "\"）
    m_bandAngleDeg = PL::CORNER_RIGHT ? PL::BAND_ANGLE_RIGHT : PL::BAND_ANGLE_LEFT;
    const sf::Vector2f corner = PL::CORNER_RIGHT
        ? sf::Vector2f(w - PL::CORNER_MARGIN, h - PL::CORNER_MARGIN)
        : sf::Vector2f(PL::CORNER_MARGIN,     h - PL::CORNER_MARGIN);

    // 两条屏幕边方向（从角点指向屏内）
    const sf::Vector2f e1 = PL::CORNER_RIGHT ? sf::Vector2f(-1.f, 0.f)
                                             : sf::Vector2f( 1.f, 0.f);
    const sf::Vector2f e2(0.f, -1.f);

    // 斜切楔形：顶点 = 角点 + 沿两条边各切 CUT_SIZE
    auto buildWedge = [&](sf::ConvexShape& shape, float cut) {
        shape.setPoint(0, corner);
        shape.setPoint(1, corner + e1 * cut);
        shape.setPoint(2, corner + e2 * cut);
    };
    buildWedge(m_wedgeOuter, PL::CUT_SIZE);
    buildWedge(m_wedgeInner, PL::CUT_SIZE - PL::LAYER_INSET);

    // 斜边中点 + 指向角点的法线（两角落通用）
    const sf::Vector2f mid = corner + (e1 + e2) * (PL::CUT_SIZE * 0.5f);
    sf::Vector2f nCorner = e1 + e2;
    const float nl = std::hypot(nCorner.x, nCorner.y);
    nCorner = (nl > 1e-6f) ? sf::Vector2f(-nCorner.x / nl, -nCorner.y / nl)
                           : sf::Vector2f(0.f, 1.f);

    // 选项基准点：从切边往角内移 ITEM_INSET（落在宽的一侧）
    m_itemAnchor = mid + nCorner * PL::ITEM_INSET;
}

// ============================================================
// 选项几何 / 交互
// ============================================================

sf::Vector2f PausePage::itemPosition(int i) const {
    const int n = static_cast<int>(m_items.size());
    const float t = (n <= 1)
        ? 0.5f
        : PL::ITEM_T_START + (PL::ITEM_T_END - PL::ITEM_T_START)
              * (static_cast<float>(i) / static_cast<float>(n - 1));
    const float hyp = PL::CUT_SIZE * kSQRT2;   // 斜边长
    return m_itemAnchor + dirDeg(m_bandAngleDeg) * ((t - 0.5f) * hyp);
}

int PausePage::hitTest(const sf::Vector2i& pixel) const {
    const sf::Vector2f p(static_cast<float>(pixel.x), static_cast<float>(pixel.y));
    int best = -1;
    float bestD2 = PL::ITEM_HIT_R * PL::ITEM_HIT_R;
    for (int i = 0; i < static_cast<int>(m_items.size()); ++i) {
        const sf::Vector2f d = p - itemPosition(i);
        const float d2 = d.x * d.x + d.y * d.y;
        if (d2 < bestD2) { bestD2 = d2; best = i; }
    }
    return best;
}

void PausePage::step(int delta) {
    if (m_items.empty()) return;
    m_selected = std::clamp(m_selected + delta, 0, static_cast<int>(m_items.size()) - 1);
}

void PausePage::activate(int index) {
    if (index < 0 || index >= static_cast<int>(m_items.size())) return;
    if (m_items[index].onActivate) m_items[index].onActivate();
}

void PausePage::handleEvent(const sf::Event& event, sf::RenderWindow& window) {
    (void)window;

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
        default: break;
        }
    } else if (const auto* kr = event.getIf<sf::Event::KeyReleased>()) {
        switch (kr->code) {
        case sf::Keyboard::Key::Up:    m_upHeld    = false; break;
        case sf::Keyboard::Key::Down:  m_downHeld  = false; break;
        case sf::Keyboard::Key::Enter:
        case sf::Keyboard::Key::Space: m_enterHeld = false; break;
        default: break;
        }
    } else if (const auto* mb = event.getIf<sf::Event::MouseButtonPressed>()) {
        if (mb->button == sf::Mouse::Button::Left) {
            const int hit = hitTest(mb->position);
            if (hit >= 0) { m_selected = hit; activate(hit); }
        }
    }
}

void PausePage::update(float deltaTime) {
    (void)deltaTime;
    if (!m_window || m_items.empty()) return;
    const int hit = hitTest(sf::Mouse::getPosition(*m_window));
    if (hit >= 0) m_selected = hit;   // 悬停即选中
}

// ============================================================
// 渲染
// ============================================================

void PausePage::render(sf::RenderWindow& window) {
    // 全屏发灰
    window.draw(m_grayOverlay);

    // 斜切楔形（外描边 + 内主体）
    window.draw(m_wedgeOuter);
    window.draw(m_wedgeInner);

    // 选项：倾斜文字（选中变白），位于楔形宽的一侧
    for (int i = 0; i < static_cast<int>(m_items.size()); ++i) {
        const bool sel = (i == m_selected);
        m_text.setString(sf::String::fromUtf8(m_items[i].label.begin(),
                                              m_items[i].label.end()));
        m_text.setFillColor(sel ? PL::ITEM_HL : PL::ITEM_NORMAL);
        const sf::FloatRect lb = m_text.getLocalBounds();
        m_text.setOrigin(lb.position + lb.size * 0.5f);
        m_text.setPosition(itemPosition(i));
        m_text.setRotation(sf::degrees(m_bandAngleDeg));
        window.draw(m_text);
    }

    m_mouseCrosshair.drawAt(window, 1.f);
}
