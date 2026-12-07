#include "MissileQueueWidget.h"
#include "layout/DefaultLayout.h"
#include "UiTheme.h"
#include "core/Icon.h"
#include "../core/Palette.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {

namespace L = MissileQueueLayout;

sf::Color iconColor(bool capable) {
    return Palette::alpha(capable ? Palette::INSTRUMENT : Palette::GRAY,
                          Palette::A_EMPH);
}
sf::Color lineColor(bool capable) {
    return Palette::alpha(capable ? Palette::INSTRUMENT : Palette::GRAY,
                          Palette::A_TRACE);
}
sf::Color textColor(bool capable) {
    return Palette::alpha(capable ? Palette::INSTRUMENT : Palette::GRAY,
                          capable ? Palette::A_LABEL : Palette::A_EMPH);
}

}  // namespace

MissileQueueWidget::MissileQueueWidget() {
    m_text.setCharacterSize(L::FONT);
    m_text.setColor(textColor(true));
}

void MissileQueueWidget::update(float dt, int interceptorPending, int asmPending,
                                bool launchCapable) {
    m_capable = launchCapable;
    advance(m_interceptor, interceptorPending, dt);
    advance(m_asm, asmPending, dt);

    char buf[64];
    std::snprintf(buf, sizeof(buf), "待发 拦截弹: %d 反舰弹: %d",
                  m_interceptor.pending, m_asm.pending);
    if (m_textCache != buf) {
        m_text.setText(buf);
        m_textCache = buf;
    }
    m_text.setColor(textColor(m_capable));
}

// 队列变短 k 格 → 已画图标整体仍偏右 k 格，再按 ease-out 滑回；
// 滑动中再次变短 = 在当前剩余位移上累加，并重新计 0.5s。
void MissileQueueWidget::advance(Row& row, int pending, float dt) {
    const int prev = row.pending;
    row.pending = std::max(0, pending);

    if (row.pending < prev) {
        row.shiftPx = (row.sliding ? row.shiftPx : 0.f)
                    + static_cast<float>(prev - row.pending) * L::PITCH;
        row.startPx = row.shiftPx;
        row.elapsed = 0.f;
        row.sliding = true;
    }
    if (!row.sliding) return;

    row.elapsed += dt;
    const float t = std::min(1.f, row.elapsed / L::SLIDE_SECONDS);
    const float k = 1.f - t;
    row.shiftPx = row.startPx * k * k * k;
    if (t >= 1.f) {
        row.sliding = false;
        row.shiftPx = 0.f;
    }
}

void MissileQueueWidget::layoutForWindow(const sf::Vector2u& windowSize) {
    m_width    = static_cast<float>(L::CAPACITY - 1) * L::PITCH + L::ICON;
    m_iconLeft = static_cast<float>(windowSize.x) - L::RIGHT_MARGIN - m_width;
    m_lineY    = static_cast<float>(windowSize.y) * 0.5f;
    m_asmY         = m_lineY - L::ROW_GAP - L::ROW_H * 0.5f;
    m_interceptorY = m_lineY - L::ROW_GAP - L::ROW_H * 1.5f;

    m_text.setPosition({m_iconLeft, m_lineY + L::LINE_THICK * 0.5f + L::TEXT_GAP});
}

void MissileQueueWidget::render(sf::RenderWindow& window) {
    const sf::Color c = iconColor(m_capable);
    drawRow(window, m_interceptor, m_interceptorY, "intercepter", c);
    drawRow(window, m_asm, m_asmY, "asm", c);
    UiTheme::drawHLine(window, m_iconLeft, m_iconLeft + m_width, m_lineY,
                       lineColor(m_capable), L::LINE_THICK);
    m_text.draw(window);
}

void MissileQueueWidget::drawRow(sf::RenderWindow& window, const Row& row,
                                 float centerY, const char* icon,
                                 sf::Color color) const {
    const int shown = std::min(row.pending, L::CAPACITY);
    for (int i = 0; i < shown; ++i) {
        const float cx = m_iconLeft + L::ICON * 0.5f
                       + static_cast<float>(i) * L::PITCH + row.shiftPx;
        UiIcon::draw(window, icon, {cx, centerY}, color, L::ICON);
    }
}
