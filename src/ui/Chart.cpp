#include "Chart.h"
#include "Widget.h"    // TextRender（图例文字）
#include <cstdio>      // std::snprintf（图例数值）
#include "layout/DefaultLayout.h"
#include <algorithm>
#include <utility>

using namespace ChartLayout;

Chart::Chart(float x, float y) : m_x(x), m_y(y) {
    m_frame.setSize({W, contentHeight()});
    m_frame.setPosition({m_x, m_y});
    m_frame.setFillColor(sf::Color::Transparent);
    m_frame.setOutlineThickness(1.f);
    m_frame.setOutlineColor(FRAME);
    m_line.setPrimitiveType(sf::PrimitiveType::LineStrip);
}

float Chart::legendHeight() const {
    if (m_series.empty()) return 0.f;
    return LEGEND_GAP + static_cast<float>(m_series.size()) * LEGEND_ROW_H;
}

float Chart::contentHeight() const { return H + legendHeight(); }

void Chart::addSeries(Getter get, sf::Color color, const char* name, const char* unit) {
    Series s;
    s.get = std::move(get);
    s.color = color;
    s.name = name ? name : "";
    s.unit = unit ? unit : "";
    s.samples.assign(POINTS, 0.f);
    m_series.push_back(std::move(s));
}

void Chart::setPosition(float x, float y) {
    m_x = x;
    m_y = y;
    m_frame.setPosition({m_x, m_y});
}

// ============================================================
// 采样：每 SAMPLE_EVERY 帧一次
// ============================================================
// 与渲染帧率解耦的目的：点数固定 → 时间窗近似恒定，不随性能波动而变。
// （不引入真实时间戳，是为了让本类不依赖 dt，保持 Instrument 的纯只读契约。）

void Chart::bind(const TelemetrySnapshot& snap) {
    // ★ 当前值【每帧】取：图例要显示实时值，与"每 N 帧才采一点"的折线采样解耦。
    for (Series& s : m_series) s.last = s.get ? s.get(snap) : 0.f;

    if (++m_tick < SAMPLE_EVERY) return;
    m_tick = 0;

    for (Series& s : m_series) {
        s.samples[s.head] = s.last;   // 采样点直接用刚取的值，不重复调 getter
        s.head = (s.head + 1) % s.samples.size();
        if (s.count < s.samples.size()) ++s.count;

        // ── 自动量程：先取窗口内实测极值，再强制下限 ──
        if (s.count == 0) continue;
        const std::size_t first = firstIndex(s);
        float lo = s.samples[first];
        float hi = lo;
        for (std::size_t k = 1; k < s.count; ++k) {
            const float v = s.samples[(first + k) % s.samples.size()];
            lo = std::min(lo, v);
            hi = std::max(hi, v);
        }
        if (hi - lo < MIN_RANGE) {   // 接近常数 → 以中值为中心撑到最小量程
            const float mid = (hi + lo) * 0.5f;
            lo = mid - MIN_RANGE * 0.5f;
            hi = mid + MIN_RANGE * 0.5f;
        }
        s.lo = lo;
        s.hi = hi;
    }
}

// ============================================================
// 绘制
// ============================================================

void Chart::render(sf::RenderWindow& window) {
    window.draw(m_frame);

    const float innerX = m_x + PAD;
    const float innerY = m_y + PAD;
    const float innerW = W - 2.f * PAD;
    const float innerH = H - 2.f * PAD;   // ★ 只到图底：图例在图【框外】的下方，不能算进绘图区
    if (innerW <= 0.f || innerH <= 0.f) return;

    for (const Series& s : m_series) {
        if (s.count < 2) continue;   // 一个点连不成线

        const std::size_t cap = s.samples.size();
        const std::size_t first = firstIndex(s);
        const float range = (s.hi - s.lo > 0.f) ? (s.hi - s.lo) : 1.f;

        m_line.clear();
        for (std::size_t k = 0; k < s.count; ++k) {
            const float v = s.samples[(first + k) % cap];
            // x：按【满容量】铺满横轴，新点贴右缘 → 曲线从右往左生长，时间轴尺度恒定
            const float tx = (cap > 1)
                ? static_cast<float>(k + (cap - s.count)) / static_cast<float>(cap - 1)
                : 0.f;
            const float fy = innerY + innerH * (1.f - (v - s.lo) / range);
            m_line.append(sf::Vertex{{innerX + innerW * tx, fy}, s.color});
        }
        window.draw(m_line);
    }

    drawLegend(window);   // 图例画在图框【之外】的下方（故不计入上面的 innerH）
}

// ============================================================
// 图例：色块 + 名称 + 当前值
// ============================================================
// ★ 为什么值取 %.3g：各条曲线量纲差得远（推力 ~1e6 N、油门 ~1），
//   固定小数位要么丢精度要么全是零；3 位有效数字对"看趋势时的读数"够用。

void Chart::drawLegend(sf::RenderWindow& window) {
    if (m_series.empty()) return;

    TextRender          label;    // 局部对象：一帧只画一次，构造成本可忽略（不必多养成员）
    sf::RectangleShape  swatch;   // 同上（也不污染 m_frame 的描边状态）
    float y = m_y + H + LEGEND_GAP;

    for (const Series& s : m_series) {
        const float cy    = y + LEGEND_ROW_H * 0.5f;
        const float textX = m_x + LEGEND_SWATCH + LEGEND_SWATCH_GAP;

        swatch.setSize({LEGEND_SWATCH, LEGEND_SWATCH});
        swatch.setPosition({m_x, cy - LEGEND_SWATCH * 0.5f});
        swatch.setFillColor(s.color);
        window.draw(swatch);

        label.setCharacterSize(LEGEND_FONT);
        label.setColor(LEGEND_TEXT);
        label.setText(s.name ? s.name : "");
        label.setLeftCentered({textX, cy});
        label.draw(window);

        // 值接在名称右侧：用实测的字形宽度定位，避免给每行猜一个固定列宽
        const float nameW = label.getLocalBounds().size.x;
        char buf[32];
        const bool hasUnit = s.unit && *s.unit;
        std::snprintf(buf, sizeof(buf), hasUnit ? "%.3g %s" : "%.3g",
                      static_cast<double>(s.last), s.unit);
        label.setText(buf);
        label.setColor(s.color);
        label.setLeftCentered({textX + nameW + LEGEND_VALUE_DX, cy});
        label.draw(window);

        y += LEGEND_ROW_H;
    }
}
