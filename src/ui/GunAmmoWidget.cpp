#include "GunAmmoWidget.h"
#include "UiTheme.h"
#include "../core/Palette.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {

// ── 视觉口径（屏幕像素）──
constexpr float kBarW      = 44.f;            // 原 22 的 2x
constexpr float kBarH      = 103.2f;          // 原 86 的 1.2x
constexpr float kChamfer   = kBarW / 3.f;     // 短边（宽）的 1/3
constexpr float kBarGap    = 10.f;
constexpr float kNameH     = 18.f;
constexpr float kTextGap   = 4.f;
constexpr float kPctH      = 16.f;
constexpr float kInnerGap  = 2.f;   // 外轮廓与内部填充的间距

constexpr unsigned kNameSize = 14;
constexpr unsigned kPctSize  = 12;

const sf::Color kBacking = Palette::alpha(Palette::DARK_BASE, 235);
const sf::Color kOutline = Palette::alpha(Palette::INSTRUMENT, Palette::A_TRACE);
const sf::Color kFill    = Palette::alpha(Palette::INSTRUMENT, Palette::A_LABEL);
const sf::Color kFillSel = Palette::alpha(Palette::INSTRUMENT, Palette::A_EMPH);
const sf::Color kName    = Palette::alpha(Palette::INSTRUMENT, Palette::A_LABEL);
const sf::Color kNameSel = Palette::alpha(Palette::INSTRUMENT, Palette::A_EMPH);
const sf::Color kDead    = Palette::alpha(Palette::RED, 120);

void setPentagon(sf::ConvexShape& s, float x, float y, float w, float h, float c) {
    s.setPointCount(5);
    s.setPoint(0, {x + c, y});
    s.setPoint(1, {x + w, y});
    s.setPoint(2, {x + w, y + h});
    s.setPoint(3, {x, y + h});
    s.setPoint(4, {x, y + c});
}

// 从底部裁切内缩后的五边形，得到按余量高度填充的凸形。
//   inset = 外轮廓与填充之间的留白；填充不碰外边框。
void setFillShape(sf::ConvexShape& s, float x, float y, float w, float h,
                  float c, float inset, float ratio, const sf::Color& color) {
    ratio = std::clamp(ratio, 0.f, 1.f);
    if (ratio <= 0.f) {
        s.setPointCount(0);
        return;
    }

    const float d  = inset;
    const float il = x + d;
    const float ir = x + w - d;
    const float it = y + d;
    const float ib = y + h - d;
    const float ih = ib - it;
    if (ih <= 0.f || ir <= il) {
        s.setPointCount(0);
        return;
    }

    // 内缩后的左上斜边端点；45° 斜边向内平移 d 后，x/y 各退 d*(√2-1)。
    const float kDiag = d * 0.41421356f;   // √2 - 1
    const float ax = x + c + kDiag;        // 内斜边上端 x
    const float ay = it;                   // 内斜边上端 y
    const float ey = y + c + kDiag;        // 内斜边下端 y（x = il）

    const float fy = ib - ih * ratio;
    if (fy >= ib) {
        s.setPointCount(0);
        return;
    }

    if (fy < ey - 1e-3f) {
        s.setPointCount(5);
        s.setPoint(0, {ax + ay - fy, fy});  // 与内斜边交点（斜边 x+y=ax+ay）
        s.setPoint(1, {ir, fy});
        s.setPoint(2, {ir, ib});
        s.setPoint(3, {il, ib});
        s.setPoint(4, {il, ey});
    } else {
        s.setPointCount(4);
        s.setPoint(0, {il, fy});
        s.setPoint(1, {ir, fy});
        s.setPoint(2, {ir, ib});
        s.setPoint(3, {il, ib});
    }
    s.setFillColor(color);
}

}  // namespace

void GunAmmoWidget::setData(const TelemetrySnapshot::TurretStatus* turret) {
    if (!turret || turret->slots.empty()) {
        clear();
        return;
    }

    m_slots.clear();
    m_slots.reserve(turret->slots.size());
    for (int i = 0; i < static_cast<int>(turret->slots.size()); ++i) {
        const auto& s = turret->slots[static_cast<size_t>(i)];
        Slot v;
        v.name     = s.name ? s.name : "";
        v.ammo     = s.ammo;
        v.cap      = s.capacity;
        v.selected = (i == turret->currentSlot);
        m_slots.push_back(std::move(v));
    }
    m_alive = turret->alive;

    const int n = static_cast<int>(m_slots.size());
    if (static_cast<int>(m_nameText.size()) != n) m_nameText.resize(static_cast<size_t>(n));
    if (static_cast<int>(m_pctText.size()) != n)  m_pctText.resize(static_cast<size_t>(n));

    m_totalW = static_cast<float>(n) * kBarW + static_cast<float>(n - 1) * kBarGap;
    m_totalH = kNameH + kTextGap + kBarH + kTextGap + kPctH;
    m_visible = (n > 0);
}

void GunAmmoWidget::clear() {
    m_slots.clear();
    m_nameText.clear();
    m_pctText.clear();
    m_visible = false;
}

void GunAmmoWidget::render(sf::RenderWindow& window) {
    if (!m_visible) return;

    for (int i = 0; i < static_cast<int>(m_slots.size()); ++i) {
        const auto& s = m_slots[static_cast<size_t>(i)];
        const float x = m_pos.x + static_cast<float>(i) * (kBarW + kBarGap);
        const float y = m_pos.y + kNameH + kTextGap;

        const float ratio = (s.cap > 0.f) ? std::clamp(s.ammo / s.cap, 0.f, 1.f) : 0.f;
        const bool  dead  = !m_alive;
        const sf::Color fill  = dead ? kDead : (s.selected ? kFillSel : kFill);
        const sf::Color outline = dead ? kDead
                                 : (s.selected ? Palette::INSTRUMENT : kOutline);

        // 底色 + 描边
        sf::ConvexShape bg;
        setPentagon(bg, x, y, kBarW, kBarH, kChamfer);
        bg.setFillColor(kBacking);
        bg.setOutlineThickness(s.selected ? 2.f : 1.f);
        bg.setOutlineColor(outline);
        window.draw(bg);

        // 按百分比从底部填充
        sf::ConvexShape fillShape;
        setFillShape(fillShape, x, y, kBarW, kBarH, kChamfer, kInnerGap,
                     ratio, fill);
        if (fillShape.getPointCount() > 0) window.draw(fillShape);

        // 描边再画一次，防止填充盖住内缘
        sf::ConvexShape border;
        setPentagon(border, x, y, kBarW, kBarH, kChamfer);
        border.setFillColor(sf::Color::Transparent);
        border.setOutlineThickness(s.selected ? 2.f : 1.f);
        border.setOutlineColor(outline);
        window.draw(border);

        const sf::Color textCol = dead ? kDead
                                 : (s.selected ? kNameSel : kName);

        // 上方弹种名
        m_nameText[static_cast<size_t>(i)].setCharacterSize(kNameSize);
        m_nameText[static_cast<size_t>(i)].setColor(textCol);
        m_nameText[static_cast<size_t>(i)].setText(s.name);
        m_nameText[static_cast<size_t>(i)].setLeftCentered(
            {x, m_pos.y + kNameH * 0.5f});
        m_nameText[static_cast<size_t>(i)].draw(window);

        // 下方余量百分比
        const int pct = static_cast<int>(std::lround(ratio * 100.f));
        char buf[16];
        std::snprintf(buf, sizeof(buf), "%d%%", pct);
        m_pctText[static_cast<size_t>(i)].setCharacterSize(kPctSize);
        m_pctText[static_cast<size_t>(i)].setColor(dead ? kDead : kName);
        m_pctText[static_cast<size_t>(i)].setText(buf);
        m_pctText[static_cast<size_t>(i)].setLeftCentered(
            {x, y + kBarH + kTextGap + kPctH * 0.5f});
        m_pctText[static_cast<size_t>(i)].draw(window);
    }
}
