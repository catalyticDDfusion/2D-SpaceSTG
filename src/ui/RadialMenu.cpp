#include "RadialMenu.h"
#include "layout/RadialMenuLayout.h"
#include "Utility.h"
#include <cmath>
#include <algorithm>

namespace RML = RadialMenuLayout;

namespace {

constexpr float kPI = 3.14159265f;

float toRad(float deg) { return deg * kPI / 180.f; }

sf::Color lerpColor(const sf::Color& a, const sf::Color& b, float t) {
    t = std::clamp(t, 0.f, 1.f);
    auto mix = [t](std::uint8_t x, std::uint8_t y) {
        return static_cast<std::uint8_t>(static_cast<float>(x) +
                                         (static_cast<float>(y) - static_cast<float>(x)) * t);
    };
    return sf::Color(mix(a.r, b.r), mix(a.g, b.g), mix(a.b, b.b), mix(a.a, b.a));
}

}  // namespace

// ============================================================
// 构造 / 内容
// ============================================================

RadialMenu::RadialMenu()
    : m_text(getSharedFont(), "", RML::ITEM_SIZE)
{
    m_text.setFillColor(RML::ITEM_NORMAL);
    // ★ 从布局常量接入几何参数（此前 m_radius/m_slotDeg 只有默认值，
    //   导致 RML::RADIUS / RML::SLOT_DEG 改动不生效）
    m_radius  = RML::RADIUS;
    m_slotDeg = RML::SLOT_DEG;
}

void RadialMenu::addItem(const std::string& label, std::function<void()> onActivate) {
    m_items.push_back({label, std::move(onActivate)});
    if (m_selected >= static_cast<int>(m_items.size()))
        m_selected = static_cast<int>(m_items.size()) - 1;
}

void RadialMenu::clear() {
    m_items.clear();
    m_selected   = 0;
    m_display    = 0.f;
    m_displayVel = 0.f;
}

void RadialMenu::setSelected(int index) {
    if (m_items.empty()) return;
    m_selected = std::clamp(index, 0, static_cast<int>(m_items.size()) - 1);
}

void RadialMenu::step(int delta) {
    setSelected(m_selected + delta);
}

// ============================================================
// 几何
// ============================================================

sf::Vector2f RadialMenu::dirDeg(float deg) {
    const float r = toRad(deg);
    return {std::cos(r), std::sin(r)};
}

float RadialMenu::itemAngleDeg(int i) const {
    return (static_cast<float>(i) - m_display) * m_slotDeg;
}

sf::Vector2f RadialMenu::itemPosition(int i) const {
    return m_pivot + dirDeg(itemAngleDeg(i)) * m_radius;
}

void RadialMenu::layoutForWindow(const sf::RenderWindow& window) {
    const sf::Vector2u ws = window.getSize();
    // 轴心由"选中项屏幕 x − 半径"反推：加大半径只改曲率，选中项位置不动
    m_pivot = sf::Vector2f(RML::ITEM_X - RML::RADIUS,
                           static_cast<float>(ws.y) * RML::PIVOT_Y_FRAC);
}

// ============================================================
// 事件
// ============================================================

void RadialMenu::handleEvent(const sf::Event& event, const sf::RenderWindow& window) {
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
            if (hit >= 0) { setSelected(hit); activate(hit); }
        }
    } else if (const auto* mw = event.getIf<sf::Event::MouseWheelScrolled>()) {
        if (mw->wheel == sf::Mouse::Wheel::Vertical && mw->delta != 0.f) {
            step(mw->delta > 0.f ? -1 : +1);   // 上滚 = 上一项，下滚 = 下一项
        }
    }
}

int RadialMenu::hitTest(const sf::Vector2i& pixel) const {
    const sf::Vector2f p(static_cast<float>(pixel.x), static_cast<float>(pixel.y));
    const float reach = RML::CLICK_REACH;
    for (int i = 0; i < static_cast<int>(m_items.size()); ++i) {
        const sf::Vector2f labelCenter =
            itemPosition(i) + dirDeg(itemAngleDeg(i)) * RML::LABEL_OUT;
        const sf::Vector2f d = p - labelCenter;
        if (d.x * d.x + d.y * d.y < reach * reach) return i;
    }
    return -1;
}

void RadialMenu::activate(int index) {
    if (index < 0 || index >= static_cast<int>(m_items.size())) return;
    if (m_items[index].onActivate) m_items[index].onActivate();
}

// ============================================================
// 更新（弹簧吸附）
// ============================================================

void RadialMenu::update(float dt) {
    const int n = static_cast<int>(m_items.size());
    if (n == 0) return;
    if (n == 1) { m_display = 0.f; m_displayVel = 0.f; return; }

    // 键盘 ↑/↓ 与鼠标滚轮都只改 selected，统一交给下方弹簧吸附
    // 阻尼弹簧吸附到 selected（有回弹 = 粘性）
    const float lo = 0.f, hi = static_cast<float>(n - 1);
    const float acc = RML::SPRING_K * (static_cast<float>(m_selected) - m_display)
                    - RML::DAMP_C * m_displayVel;
    m_displayVel += acc * dt;
    m_display    += m_displayVel * dt;
    if (m_display < lo) { m_display = lo; if (m_displayVel < 0.f) m_displayVel = 0.f; }
    if (m_display > hi) { m_display = hi; if (m_displayVel > 0.f) m_displayVel = 0.f; }
}

// ============================================================
// 渲染
// ============================================================

void RadialMenu::render(sf::RenderWindow& window) {
    const int n = static_cast<int>(m_items.size());
    if (n == 0) return;

    // ── 深灰底部：沿弧的环带（转盘"轨道"，垫在菜单项下面）──
    {
        const float a0 = itemAngleDeg(0) - RML::BASE_PAD_DEG;
        const float a1 = itemAngleDeg(n - 1) + RML::BASE_PAD_DEG;
        const float rIn  = m_radius - RML::BASE_THICKNESS * 0.5f;
        const float rOut = m_radius + RML::BASE_THICKNESS * 0.5f;
        constexpr int SEG = 64;
        sf::VertexArray band(sf::PrimitiveType::TriangleStrip);
        for (int k = 0; k <= SEG; ++k) {
            const float a = a0 + (a1 - a0) * (static_cast<float>(k) / SEG);
            const sf::Vector2f d = dirDeg(a);
            band.append(sf::Vertex{m_pivot + d * rIn,  RML::BASE});
            band.append(sf::Vertex{m_pivot + d * rOut, RML::BASE});
        }
        window.draw(band);
    }

    // ── 菜单项：径向文字（越接近 0° 越亮、越大）──
    for (int i = 0; i < n; ++i) {
        const float ang = itemAngleDeg(i);
        const float norm = ang / RML::HL_SIGMA_DEG;
        const float e = std::exp(-norm * norm);

        const sf::Vector2f labelCenter =
            itemPosition(i) + dirDeg(ang) * RML::LABEL_OUT;
        const float scale = RML::SCALE_BASE + RML::SCALE_GAIN * e;
        m_text.setString(sf::String::fromUtf8(m_items[i].label.begin(),
                                              m_items[i].label.end()));
        m_text.setFillColor(lerpColor(RML::ITEM_NORMAL, RML::ITEM_HL, e));
        m_text.setScale({scale, scale});
        const sf::FloatRect lb = m_text.getLocalBounds();
        m_text.setOrigin(lb.position + lb.size * 0.5f);
        m_text.setPosition(labelCenter);
        m_text.setRotation(sf::degrees(ang));   // 径向朝外
        window.draw(m_text);
    }
}
