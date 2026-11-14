#pragma once
#include "TimeSeries.h"
#include <string>

// ============================================================
// LineChart — 时序折线图（自动量程 + 档位滞回 + 右侧上下限刻度）
// ============================================================
// ★ 同图所有曲线共用本图量程 ⇒ 只放同类数值，不同量纲各开一张图。
class LineChart : public TimeSeries {
public:
    LineChart(float x, float y);

protected:
    void updateRange() override;
    void drawPlot(sf::RenderWindow& window, const sf::FloatRect& inner) override;
    std::string scaleLabelHi() const override;
    std::string scaleLabelLo() const override;

private:
    sf::VertexArray m_line;
    bool m_ranged = false;       // 是否已有过一次量程（首帧直接落档，不走滞回）
};
