#include "PieShareChart.h"
#include "layout/ChartLayout.h"
#include "outputFormat.h"
#include <algorithm>

using namespace ChartLayout;

PieShareChart::PieShareChart(float x, float y) : TimeSeries(x, y) {
    m_area.setPrimitiveType(sf::PrimitiveType::TriangleStrip);
    m_lo = 0.f;      // 份额总和恒为 100% ⇒ 量程固定，不随数据变化
    m_hi = 100.f;
    m_legendHorizontal = true;   // 比例图：图例（DD / DT / D3He）横排一行
}

// 原始值 → 百分比：先各自夹到非负，再按本帧总和归一化。
// Σ=0（停机 / 未起堆）→ 原样留 0，图面塌成一条底线，而不是除零。
void PieShareChart::normalizeValues() {
    float sum = 0.f;
    for (Series& s : m_series) {
        if (s.last < 0.f) s.last = 0.f;
        sum += s.last;
    }
    if (sum <= 0.f) return;
    for (Series& s : m_series) s.last = s.last / sum * 100.f;
}

void PieShareChart::updateRange() {}   // 量程固定 0–100%，见构造函数

void PieShareChart::drawPlot(sf::RenderWindow& window, const sf::FloatRect& inner) {
    if (m_series.empty()) return;

    // 各系列在 bind() 里同步写入 ⇒ count/head 一致，列号可直接跨系列共用
    const Series& s0 = m_series[0];
    if (s0.count < 2) return;                 // 一个点连不成面

    const std::size_t cap = s0.samples.size();
    const std::size_t fst = firstIndex(s0);
    if (m_base.size() != cap) m_base.assign(cap, 0.f);
    std::fill(m_base.begin(), m_base.end(), 0.f);

    for (const Series& s : m_series) {
        m_area.clear();
        for (std::size_t k = 0; k < s.count; ++k) {
            const float v  = s.samples[(fst + k) % cap];
            const float lo = m_base[k];        // 堆在下方的累计高度
            const float hi = lo + v;
            // x：按【满容量】铺满横轴，新点贴右缘（与折线图同一套轴尺度）
            const float tx = (cap > 1)
                ? static_cast<float>(k + (cap - s.count)) / static_cast<float>(cap - 1)
                : 0.f;
            const float px = inner.position.x + inner.size.x * tx;
            m_area.append(sf::Vertex{{px, yToPixel(hi, inner)}, s.color});   // 上沿
            m_area.append(sf::Vertex{{px, yToPixel(lo, inner)}, s.color});   // 下沿
            m_base[k] = hi;
        }
        window.draw(m_area);
    }
}

// 刻度文字：份额恒以 % 为单位（值本身已是 0–100，故 numFormat(100,"%") 正好印出 "100%"）
std::string PieShareChart::scaleLabelHi() const {
    return outputFormat::numFormat(m_hi, "%", outputFormat::Style::Prefix);
}

std::string PieShareChart::scaleLabelLo() const {
    return outputFormat::numFormat(m_lo, "%", outputFormat::Style::Prefix);
}
