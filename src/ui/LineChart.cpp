#include "LineChart.h"
#include "layout/ChartLayout.h"
#include "outputFormat.h"
#include <algorithm>
#include <cmath>

using namespace ChartLayout;

namespace {

// 吸附到"好看"的步长：1 / 2 / 5 × 10ⁿ（量程上下限永远是整的数）
float niceStep(float x) {
    if (!(x > 0.f)) return 1.f;
    const float e = std::pow(10.f, std::floor(std::log10(x)));
    const float m = x / e;                        // m ∈ [1, 10)
    const float n = (m <= 1.f) ? 1.f : (m <= 2.f) ? 2.f : (m <= 5.f) ? 5.f : 10.f;
    return n * e;
}

} // namespace

LineChart::LineChart(float x, float y) : TimeSeries(x, y) {
    m_line.setPrimitiveType(sf::PrimitiveType::LineStrip);
}

// updateRange — 自动量程：档位化（刻度只落在有限几档）+ 滞回（消除边界抖动）
void LineChart::updateRange() {
    if (m_series.empty()) return;

    // 窗口内实测极值（跨全部系列 —— 同图共用一套量程）
    float dataLo = 0.f, dataHi = 0.f;
    bool  got = false;
    for (const Series& s : m_series) {
        const std::size_t fst = firstIndex(s);
        for (std::size_t k = 0; k < s.count; ++k) {
            const float v = s.samples[(fst + k) % s.samples.size()];
            if (!got) { dataLo = dataHi = v; got = true; }
            else {
                if (v < dataLo) dataLo = v;
                if (v > dataHi) dataHi = v;
            }
        }
    }
    if (!got) return;

    // 数据接近常数 → 以中值为中心撑到最小跨度，免得把浮点抖动放大成满屏噪声
    const float mid  = (dataLo + dataHi) * 0.5f;
    float span = dataHi - dataLo;
    const float minSpan = std::max(std::abs(mid) * MIN_SPAN_REL, MIN_SPAN_ABS);
    if (span < minSpan) {
        dataLo = mid - minSpan * 0.5f;
        dataHi = mid + minSpan * 0.5f;
        span   = minSpan;
    }

    // ── 档位化：步长 = "数据跨度 / 目标段数"的 nice 值；量程外扩到步长整数倍 ──
    const float step = niceStep(span / TARGET_DIV);
    const float nLo  = std::floor(dataLo / step) * step;
    const float nHi  = std::ceil(dataHi / step) * step;

    if (!m_ranged) {                              // 首帧直接落档
        m_lo = nLo;
        m_hi = nHi;
        m_ranged = true;
        return;
    }

    const float curSpan   = m_hi - m_lo;
    const bool  mustGrow  = (dataLo < m_lo) || (dataHi > m_hi);        // 越界：立即换
    const bool  canShrink = (nLo <= dataLo && nHi >= dataHi)           // 新档仍包住数据
                         && (nHi - nLo < curSpan * RANGE_SHRINK);      // 且明显更紧
    if (mustGrow || canShrink) { m_lo = nLo; m_hi = nHi; }
    // 否则保持当前量程 —— 这就是滞回
}

void LineChart::drawPlot(sf::RenderWindow& window, const sf::FloatRect& inner) {
    for (const Series& s : m_series) {
        if (s.count < 2) continue;               // 一个点连不成线

        const std::size_t cap = s.samples.size();
        const std::size_t fst = firstIndex(s);

        m_line.clear();
        for (std::size_t k = 0; k < s.count; ++k) {
            const float v = s.samples[(fst + k) % cap];
            // x：按【满容量】铺满横轴，新点贴右缘 → 曲线从右往左生长，轴尺度恒定
            const float tx = (cap > 1)
                ? static_cast<float>(k + (cap - s.count)) / static_cast<float>(cap - 1)
                : 0.f;
            m_line.append(sf::Vertex{{inner.position.x + inner.size.x * tx,
                                      yToPixel(v, inner)}, *s.color});
        }
        window.draw(m_line);
    }
}

// 刻度文字：单位取首条曲线的（同图同量纲；基单位 + numFormat 自带 SI 前缀）
std::string LineChart::scaleLabelHi() const {
    const char* u = m_series.empty() ? "" : m_series[0].unit;
    return outputFormat::numFormat(m_hi, u, outputFormat::Style::Prefix);
}

std::string LineChart::scaleLabelLo() const {
    const char* u = m_series.empty() ? "" : m_series[0].unit;
    return outputFormat::numFormat(m_lo, u, outputFormat::Style::Prefix);
}
