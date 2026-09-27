#pragma once
#include "TimeSeries.h"
#include <string>
#include <vector>

// ============================================================
// PieShareChart — 份额图（堆叠面积：各系列占比，总和恒 100%）
// ============================================================
// 与折线图的三点区别：
//   · 输入仍是【原始值】(如功率 W)，但本类【自己】归一化成百分比才入缓冲 ——
//     环形缓冲与图例里存的都是 [0,100]，量程固定 0–100%，不自动量程。
//   · 各系列自下而上堆叠 ⇒ 颜色必须【不透明】（半透明会互相透出，读不出份额）。
//   · 不设最小厚度：某份额为 0 就该消失，否则总和就不再是 100%（见 normalizeValues）。
class PieShareChart : public TimeSeries {
public:
    PieShareChart(float x, float y);

protected:
    void normalizeValues() override;   // 原始值 → 百分比（每帧、写缓冲之前）
    void updateRange() override;       // 量程恒为 0–100%
    void drawPlot(sf::RenderWindow& window, const sf::FloatRect& inner) override;
    std::string scaleLabelHi() const override;
    std::string scaleLabelLo() const override;

private:
    sf::VertexArray    m_area;   // 复用：每帧 clear + append（容量不释放 → 无每帧分配）
    std::vector<float> m_base;   // 逐列已堆叠高度（%），供下一条系列当基线
};
