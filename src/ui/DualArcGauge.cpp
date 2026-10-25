#include "DualArcGauge.h"
#include "layout/DefaultLayout.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {
constexpr float kPi = 3.14159265358979323846f;
}

DualArcGauge::DualArcGauge() : m_diameter(DualArcGaugeLayout::DIAMETER) {
    m_leftArc.startDeg = -150.f;
    m_leftArc.sweepDeg =  120.f;
    m_leftArc.minV     =    0.f;
    m_leftArc.maxV     =  100.f;
    m_leftArc.label    = "加力";

    m_rightArc.startDeg =  150.f;
    m_rightArc.sweepDeg = -120.f;
    m_rightArc.minV     =   25.f;
    m_rightArc.maxV     =  400.f;
    m_rightArc.label    = "功率";
}

void DualArcGauge::setPosition(const sf::Vector2f& center) { m_center = center; }

void DualArcGauge::setValues(float powerPercent, float afterburnerPercent) {
    m_leftArc.value  = afterburnerPercent;
    m_rightArc.value = powerPercent;
}

void DualArcGauge::buildArc(sf::VertexArray& va, float a0, float a1,
                            float rOuter, float rInner, sf::Color color) const {
    constexpr int kSegments = 60;
    for (int i = 0; i <= kSegments; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSegments);
        const float a = a0 + (a1 - a0) * t;
        const float rad = a * kPi / 180.f;
        const sf::Vector2f dir(std::sin(rad), -std::cos(rad));
        va.append(sf::Vertex{m_center + dir * rOuter, color});
        va.append(sf::Vertex{m_center + dir * rInner, color});
    }
}

void DualArcGauge::drawShape(sf::RenderWindow& window, ArcShape& arc,
                             float rOuter, float rInner) {
    using namespace DualArcGaugeLayout;

    const float ratio = (arc.maxV > arc.minV)
        ? std::clamp((arc.value - arc.minV) / (arc.maxV - arc.minV), 0.f, 1.f)
        : 0.f;

    arc.track.clear();
    buildArc(arc.track, arc.startDeg, arc.startDeg + arc.sweepDeg,
             rOuter, rInner, TRACK);
    window.draw(arc.track);

    arc.fill.clear();
    if (ratio > 0.f) {
        buildArc(arc.fill, arc.startDeg, arc.startDeg + arc.sweepDeg * ratio,
                 rOuter, rInner, FILL);
        window.draw(arc.fill);
    }

    if (!arc.init) {
        arc.text.setCharacterSize(LABEL_FONT);
        arc.text.setColor(TEXT);
        arc.labelText.setCharacterSize(LABEL_FONT);
        arc.labelText.setColor(TEXT);
        arc.init = true;
    }
    arc.text.setText(std::to_string(static_cast<int>(arc.value)) + "%");
    arc.labelText.setText(arc.label);

    // 标签：文字下沿对齐弧下沿；左弧右对齐、右弧左对齐，文字在弧下端一侧。
    const float a0 = arc.startDeg;
    const float a1 = arc.startDeg + arc.sweepDeg;
    const bool  leftArc = (a0 < 0.f && a1 < 0.f);
    const float rad = a0 * kPi / 180.f;
    const float endX = m_center.x + rOuter * std::sin(rad);
    const float endY = m_center.y - rOuter * std::cos(rad);
    const float startY = m_center.y + rOuter * std::cos(rad);
    const sf::FloatRect lb = arc.text.getLocalBounds();
    const float w = lb.size.x;
    const float h = lb.size.y;
    const float cx = leftArc ? (endX - w * 0.5f - 30.f) : (endX + w * 0.5f + 30.f);
    const float labelX = leftArc ? (endX - 60.f) : (endX + 60.f);
    const float cy = endY - h * 0.5f;    // 下沿贴 endY
    const float labelY = startY + h * 0.5f;   // 下沿贴 startY
    arc.labelText.setCentered({labelX, labelY});
    arc.labelText.draw(window);
    arc.text.setCentered({cx, cy});
    arc.text.draw(window);
}

void DualArcGauge::draw(sf::RenderWindow& window) {
    using namespace DualArcGaugeLayout;
    const float rOuter = m_diameter * 0.5f;
    const float rInner = rOuter - THICK;
    drawShape(window, m_leftArc,  rOuter, rInner);
    drawShape(window, m_rightArc, rOuter, rInner);
}
