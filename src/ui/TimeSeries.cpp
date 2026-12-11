#include "TimeSeries.h"
#include "UiTheme.h"
#include "layout/ChartLayout.h"
#include "outputFormat.h"
#include <algorithm>

using namespace ChartLayout;

TimeSeries::TimeSeries(float x, float y) : m_x(x), m_y(y) {}

void TimeSeries::addSeries(Getter get, sf::Color color, const char* name, const char* unit) {
    Series s;
    s.get   = std::move(get);
    s.color = color;
    s.name  = name ? name : "";
    s.unit  = unit ? unit : "";
    s.samples.assign(POINTS, 0.f);
    m_series.push_back(std::move(s));
}

void TimeSeries::setPosition(float x, float y) { m_x = x; m_y = y; }

float TimeSeries::contentHeight() const { return BOX_H + legendHeight(); }

float TimeSeries::legendHeight() const {
    if (m_series.empty()) return 0.f;
    const float rows = m_legendHorizontal ? 1.f : static_cast<float>(m_series.size());
    return LEGEND_GAP + rows * LEGEND_ROW_H;
}

void TimeSeries::bind(const TelemetrySnapshot& snap) {
    for (Series& s : m_series) s.last = s.get ? s.get(snap) : 0.f;
    normalizeValues();   // ★ 在此把原始值改写成显示值（份额图：功率 → 百分比）

    if (++m_tick < SAMPLE_EVERY) return;
    m_tick = 0;

    for (Series& s : m_series) {
        s.samples[s.head] = s.last;
        s.head = (s.head + 1) % s.samples.size();
        if (s.count < s.samples.size()) ++s.count;
    }
    updateRange();
}

float TimeSeries::yToPixel(float v, const sf::FloatRect& inner) const {
    const float range = (m_hi - m_lo > 0.f) ? (m_hi - m_lo) : 1.f;
    return inner.position.y + inner.size.y * (1.f - (v - m_lo) / range);
}

void TimeSeries::render(sf::RenderWindow& window) {
    // ★ 只描边、不填充：RectangleShape 的默认填充是【纯白】，忘了设会把整块涂白。
    m_frame.setFillColor(sf::Color::Transparent);
    m_frame.setOutlineThickness(1.f);
    m_frame.setOutlineColor(FRAME);
    m_frame.setSize({BOX_W, BOX_H});
    m_frame.setPosition({m_x, m_y});
    window.draw(m_frame);

    const sf::FloatRect inner({m_x + BOX_PAD, m_y + BOX_PAD},
                              {BOX_W - 2.f * BOX_PAD, BOX_H - 2.f * BOX_PAD});
    if (inner.size.x > 0.f && inner.size.y > 0.f) {
        for (int i = 1; i <= 3; ++i) {
            UiTheme::drawHLine(window, inner.position.x, inner.position.x + inner.size.x,
                               inner.position.y + inner.size.y * static_cast<float>(i) * 0.25f,
                               Palette::alpha(Palette::WHITE, 13), 1.f);
        }
        drawPlot(window, inner);
        drawScaleLabels(window, inner);
    }
    drawLegend(window);
}

void TimeSeries::drawScaleLabels(sf::RenderWindow& window, const sf::FloatRect& inner) {
    const float lx = inner.position.x + inner.size.x + SCALE_LABEL_DX;

    m_labelHi.setCharacterSize(SCALE_FONT);
    m_labelLo.setCharacterSize(SCALE_FONT);
    m_labelHi.setColor(SCALE_TEXT);
    m_labelLo.setColor(SCALE_TEXT);
    m_labelHi.setText(scaleLabelHi());
    m_labelLo.setText(scaleLabelLo());

    m_labelHi.setLeftCentered({lx, inner.position.y + SCALE_LABEL_INSET});
    m_labelLo.setLeftCentered({lx, inner.position.y + inner.size.y - SCALE_LABEL_INSET});
    m_labelHi.draw(window);
    m_labelLo.draw(window);
}

void TimeSeries::drawLegend(sf::RenderWindow& window) {
    if (m_series.empty()) return;
    if (m_legendNames.size() != m_series.size()) m_legendNames.resize(m_series.size());

    sf::RectangleShape swatch;
    const float top = m_y + BOX_H + LEGEND_GAP;
    float       penX = m_x;      // 【横排】时的游标；竖排不用
    const float rowCy = top + LEGEND_ROW_H * 0.5f;

    for (std::size_t i = 0; i < m_series.size(); ++i) {
        const Series& s = m_series[i];
        const float cy = m_legendHorizontal
                       ? rowCy
                       : top + LEGEND_ROW_H * (static_cast<float>(i) + 0.5f);
        const float x0 = m_legendHorizontal ? penX : m_x;

        swatch.setSize({LEGEND_SWATCH, LEGEND_SWATCH});
        swatch.setPosition({x0, cy - LEGEND_SWATCH * 0.5f});
        swatch.setFillColor(s.color);
        window.draw(swatch);

        // 名字：每曲线一个对象，内容不变 ⇒ 不重排
        TextRender& name = m_legendNames[i];
        name.setCharacterSize(LEGEND_FONT);
        name.setColor(LEGEND_TEXT);
        name.setText(s.name);
        name.setLeftCentered({x0 + LEGEND_SWATCH + LEGEND_SWATCH_GAP, cy});
        name.draw(window);

        const float nameW = name.getLocalBounds().size.x;
        const float valX  = x0 + LEGEND_SWATCH + LEGEND_SWATCH_GAP + nameW + LEGEND_VALUE_DX;
        m_legendValue.setCharacterSize(LEGEND_FONT);
        m_legendValue.setColor(s.color);
        m_legendValue.setText(outputFormat::numFormat(s.last, s.unit, outputFormat::Style::Prefix));
        m_legendValue.setLeftCentered({valX, cy});
        m_legendValue.draw(window);

        if (m_legendHorizontal)
            penX = valX + m_legendValue.getLocalBounds().size.x + LEGEND_ITEM_GAP;
    }
}
