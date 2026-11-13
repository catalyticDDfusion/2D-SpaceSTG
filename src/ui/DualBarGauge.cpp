#include "DualBarGauge.h"
#include "layout/DefaultLayout.h"
#include <algorithm>
#include <cstdint>
#include <cstdio>

namespace {

// 条填充比 = (值 − 下限) / (上限 − 下限)，与旧弧（加力 0..100 / 功率 25..400）同一映射
float fillRatio(float v, float lo, float hi) {
    if (hi <= lo) return 0.f;
    return std::clamp((v - lo) / (hi - lo), 0.f, 1.f);
}

// 四档 alpha 的下一档：A_EMPH → A_LABEL → A_TRACE → A_SURFACE（到底为止）
std::uint8_t oneStepDown(std::uint8_t a) {
    if (a >= Palette::A_EMPH)  return Palette::A_LABEL;
    if (a >= Palette::A_LABEL) return Palette::A_TRACE;
    if (a >= Palette::A_TRACE) return Palette::A_SURFACE;
    return a;
}

// 数值无变化时，元素（含数字/封口）整体降一档透明度
sf::Color dimmed(const sf::Color& c) {
    return sf::Color(c.r, c.g, c.b, oneStepDown(c.a));
}

}  // namespace

DualBarGauge::DualBarGauge() {
    using namespace DualBarGaugeLayout;

    m_afterburner.label = "加力";
    m_afterburner.minV  = 0.f;
    m_afterburner.maxV  = 100.f;

    m_power.label = "功率";
    m_power.minV  = 25.f;
    m_power.maxV  = 400.f;

    for (Bar* b : {&m_afterburner, &m_power}) {
        b->pct.setCharacterSize(PCT_FONT);
        b->name.setCharacterSize(LABEL_FONT);
        b->name.setText(b->label);
    }
}

void DualBarGauge::setCenter(const sf::Vector2f& center) { m_center = center; }

void DualBarGauge::setValues(float powerPercent, float afterburnerPercent) {
    auto feed = [](Bar& bar, float v) {
        bar.changed   = !bar.hasLast || (v != bar.lastValue);   // 数值无变化 → 降档
        bar.value     = v;
        bar.lastValue = v;
        bar.hasLast   = true;
    };
    feed(m_afterburner, afterburnerPercent);
    feed(m_power, powerPercent);
}

void DualBarGauge::drawBar(sf::RenderWindow& window, Bar& bar, float x, float y) {
    using namespace DualBarGaugeLayout;

    const float ratio = fillRatio(bar.value, bar.minV, bar.maxV);
    const float fillW = BAR_W * ratio;
    const bool  bright = bar.changed;   // 有变化 = 常态，无变化 = 整套降一档
    auto shade = [bright](const sf::Color& c) { return bright ? c : dimmed(c); };

    // 衬底段与填充段【互斥】：各占各的宽度，避免半透明填充被衬底垫亮
    if (BAR_W - fillW > 0.5f) {
        m_rect.setSize({BAR_W - fillW, BAR_H});
        m_rect.setPosition({x + fillW, y});
        m_rect.setFillColor(shade(TRACK));
        window.draw(m_rect);
    }
    if (fillW > 0.5f) {
        m_rect.setSize({fillW, BAR_H});
        m_rect.setPosition({x, y});
        m_rect.setFillColor(shade(FILL));
        window.draw(m_rect);
    }

    // 两端堵头 + 当前位置刻度（长度按条厚；中间刻度比堵头浅一档）
    const float sideLen  = BAR_H * BAR_CAP_SIDE;
    const float valueLen = BAR_H * BAR_CAP_VALUE;
    auto drawCap = [&](float cx, float len, const sf::Color& color) {
        m_rect.setFillColor(shade(color));
        m_rect.setSize({BAR_CAP_W, len});
        m_rect.setPosition({cx - BAR_CAP_W * 0.5f, y - (len - BAR_H) * 0.5f});
        window.draw(m_rect);
    };
    drawCap(x, sideLen, MARK);
    drawCap(x + BAR_W, sideLen, MARK);
    drawCap(x + fillW, valueLen, MARK_VALUE);

    // 百分比：条内左对齐（整数截断，与旧弧一致）
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%d%%", static_cast<int>(bar.value));
    bar.pct.setText(buf);
    bar.pct.setColor(shade(TEXT));
    bar.pct.setLeftCentered({x + PCT_PAD_X, y + BAR_H * 0.5f});
    bar.pct.draw(window);

    // 作用名：条下方，与条左缘对齐
    bar.name.setColor(shade(LABEL));
    bar.name.setLeftCentered({x, y + BAR_H + LABEL_GAP + static_cast<float>(LABEL_FONT) * 0.5f});
    bar.name.draw(window);
}

void DualBarGauge::draw(sf::RenderWindow& window) {
    using namespace DualBarGaugeLayout;
    const float y = m_center.y - BAR_H * 0.5f;
    drawBar(window, m_afterburner, m_center.x - BAR_GAP * 0.5f - BAR_W, y);
    drawBar(window, m_power,      m_center.x + BAR_GAP * 0.5f,        y);
}
