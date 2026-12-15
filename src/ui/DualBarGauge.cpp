#include "DualBarGauge.h"
#include "UiTheme.h"
#include "layout/DefaultLayout.h"
#include <algorithm>
#include <cstdio>

namespace {

// 条填充比
float fillRatio(float v, float lo, float hi) {
    if (hi <= lo) return 0.f;
    return std::clamp((v - lo) / (hi - lo), 0.f, 1.f);
}

}  // namespace

DualBarGauge::DualBarGauge() {
    using namespace DualBarGaugeLayout;

    m_title.setText("PROPULSION");
    m_title.setCharacterSize(TITLE_FONT);
    m_title.setLetterSpacing(LABEL_TRACK);
    m_title.setColor(LABEL);

    m_power.label = "THROTTLE";
    m_power.minV  = 25.f;
    m_power.maxV  = 400.f;
    m_power.percentText = false;   // 油门按倍率显示（1.00×），与 [0.25, 4.0] 的条同口径

    m_afterburner.label = "AFTERBURNER";
    m_afterburner.minV  = 0.f;
    m_afterburner.maxV  = 100.f;

    for (Bar* b : {&m_power, &m_afterburner}) {
        b->valueText.setCharacterSize(ROW_VALUE_FONT);
        b->valueText.setColor(TEXT);
        b->name.setCharacterSize(ROW_LABEL_FONT);
        b->name.setLetterSpacing(LABEL_TRACK);
        b->name.setColor(LABEL);
        b->name.setText(b->label);
        b->limitLo.setCharacterSize(LIMIT_FONT);
        b->limitLo.setColor(LIMIT);
        b->limitHi.setCharacterSize(LIMIT_FONT);
        b->limitHi.setColor(LIMIT);
        char lo[24], hi[24];
        if (b->percentText) {
            std::snprintf(lo, sizeof(lo), "%d%%", static_cast<int>(b->minV));
            std::snprintf(hi, sizeof(hi), "%d%%", static_cast<int>(b->maxV));
        } else {
            std::snprintf(lo, sizeof(lo), "%.2f×", b->minV / 100.f);
            std::snprintf(hi, sizeof(hi), "%.2f×", b->maxV / 100.f);
        }
        b->limitLo.setText(lo);
        b->limitHi.setText(hi);
    }
}

void DualBarGauge::setCenter(const sf::Vector2f& center) { m_center = center; }

void DualBarGauge::setValues(float powerPercent, float afterburnerPercent) {
    auto feed = [](Bar& bar, float v) {
        bar.changed   = !bar.hasLast || (v != bar.lastValue);
        bar.value     = v;
        bar.lastValue = v;
        bar.hasLast   = true;
    };
    feed(m_power, powerPercent);
    feed(m_afterburner, afterburnerPercent);
}

void DualBarGauge::drawRow(sf::RenderWindow& window, Bar& bar, float cardX, float cardY,
                           int row) {
    using namespace DualBarGaugeLayout;

    const float x0      = cardX + HUDLayout::PANEL_PAD;
    const float xEnd    = x0 + CONTENT_W;
    const float rowTop  = cardY + HUDLayout::PANEL_HEADER_H + ROW_H * static_cast<float>(row);
    const float headerY = rowTop + HEADER_DY;
    const float barY    = rowTop + BAR_DY;
    const bool  bright  = bar.changed;   // 有变化 = 提亮

    // 标题行：标签左 / 数值右
    bar.name.setLeftCentered({x0, headerY});
    bar.name.draw(window);

    char buf[16];
    if (bar.percentText)
        std::snprintf(buf, sizeof(buf), "%d%%", static_cast<int>(bar.value));
    else
        std::snprintf(buf, sizeof(buf), "%.2f×", bar.value / 100.f);
    bar.valueText.setText(buf);
    {
        const float w = bar.valueText.getLocalBounds().size.x;
        bar.valueText.setLeftCentered({xEnd - w, headerY});
        bar.valueText.draw(window);
    }

    // 全宽细条：底轨 + 填充 + 当前位置竖线
    m_rect.setSize({CONTENT_W, BAR_H});
    m_rect.setPosition({x0, barY});
    m_rect.setFillColor(TRACK);
    window.draw(m_rect);

    const float ratio = fillRatio(bar.value, bar.minV, bar.maxV);
    const float fillW = CONTENT_W * ratio;
    if (fillW > 0.5f) {
        m_rect.setSize({fillW, BAR_H});
        m_rect.setFillColor(bright ? MARK : FILL);
        window.draw(m_rect);
    }

    m_rect.setSize({3.f, BAR_H + 10.f});
    m_rect.setPosition({x0 + fillW - 1.5f, barY - 5.f});
    m_rect.setFillColor(MARK);
    window.draw(m_rect);

    // 条下量程：左下限 / 右上限
    const float limitY = barY + BAR_H + LIMIT_DY;
    bar.limitLo.setLeftCentered({x0, limitY});
    bar.limitLo.draw(window);
    {
        const float w = bar.limitHi.getLocalBounds().size.x;
        bar.limitHi.setLeftCentered({xEnd - w, limitY});
        bar.limitHi.draw(window);
    }
}

void DualBarGauge::draw(sf::RenderWindow& window) {
    using namespace DualBarGaugeLayout;

    const float cardX = m_center.x - CARD_W * 0.5f;
    const float cardY = m_center.y - CARD_H * 0.5f;

    UiTheme::drawPanel(window, sf::FloatRect({cardX, cardY}, {CARD_W, CARD_H}),
                       HUDLayout::PANEL_FILL, HUDLayout::PANEL_LINE, 1.f);

    m_title.setLeftCentered({cardX + HUDLayout::PANEL_PAD,
                             cardY + HUDLayout::PANEL_HEADER_H * 0.5f});
    m_title.draw(window);
    UiTheme::drawHLine(window, cardX + HUDLayout::PANEL_PAD,
                       cardX + CARD_W - HUDLayout::PANEL_PAD,
                       cardY + HUDLayout::PANEL_HEADER_H - 1.f, HUDLayout::PANEL_RULE, 1.f);

    drawRow(window, m_power, cardX, cardY, 0);
    drawRow(window, m_afterburner, cardX, cardY, 1);
}
