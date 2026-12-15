#include "Ui.h"
#include "outputFormat.h"
#include "../core/Palette.h"
#include <SFML/Graphics.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace {

using Poly = std::vector<sf::Vector2f>;

sf::Color paper(std::uint8_t a) { return Palette::alpha(Palette::WHITE, a); }
sf::Color inkC() { return Palette::alpha(Palette::DARK_BASE, 240); }

namespace Sch {
constexpr unsigned kLabelSize = 13;
constexpr unsigned kValueSize = 20;
constexpr unsigned kNoteSize = 12;
constexpr float kLabelTrack = 1.35f;

constexpr float kAxisX = 245.f;
constexpr float kDeutR = 48.f, kWaterR = 72.f;       // 球罐半径（原值 ×2）
constexpr float kGap = 17.4f;    // 各段统一间隔：反应堆八边形边长的一半（硬编码）
// 反应堆：八边形（与舰船 Oct 模块同一切角方向）；喷嘴：等腰梯形
constexpr float kReactorCy = 274.f, kReactorHalf = 42.f;
constexpr float kOctFlatHalf = kReactorHalf * 0.41421356f;   // 切角后水平边半宽 = h·tan22.5°
// 竖直排布：水罐底 -kGap- 反应堆顶；氘罐底 -kGap- 水罐顶；喷嘴顶 = 反应堆底 + kGap
constexpr float kWaterCy = kReactorCy - kReactorHalf - kGap - kWaterR;
constexpr float kDeutCy  = kWaterCy - kWaterR - kGap - kDeutR;
constexpr float kNozzleTop = kReactorCy + kReactorHalf + kGap;
constexpr float kNozzleTopHalf = kOctFlatHalf;           // 上底保持原尺寸
constexpr float kNozzleBaseBottomHalf = 33.6f;
constexpr float kNozzleBaseDepth = 48.f;
constexpr float kNozzleSlope =
    (kNozzleBaseBottomHalf - kNozzleTopHalf) / kNozzleBaseDepth;   // 侧边斜率保持原值
constexpr float kNozzleBottomHalf = 1.6f * kNozzleBaseBottomHalf;  // 底部 = 原先 ×1.6
constexpr float kNozzleDepth = (kNozzleBottomHalf - kNozzleTopHalf) / kNozzleSlope;
constexpr float kDeutLineX = 160.f, kWaterLineX = 335.f;
constexpr float kWaterTakeY = kWaterCy;   // 从球心高度引出
constexpr float kWaterInjectY = kNozzleTop + (2.f / 3.f) * kNozzleDepth;   // 仍取 2/3 深度处
constexpr unsigned kNozzleValueSize = kValueSize;    // 与反应堆功率同字号
// 喷管内三行文字整体上移各自半个字符高度
constexpr float kNozzleLabelY = kNozzleTop + 42.f - kLabelSize * 0.5f;
constexpr float kThrustY = kNozzleTop + 76.f - kNozzleValueSize * 0.5f;
constexpr float kVeY = kNozzleTop + 100.f - kNozzleValueSize * 0.5f;
constexpr float kPi = 3.14159265359f;
// 环形仪表：满量程只扫 300°，底部留 60° 缺口（百分比写在圆心，不占缺口）
constexpr float kRingThick = 10.f;
constexpr float kRingStart = 2.f * kPi / 3.f;   // 120°：缺口左下端，顺时针扫过左/上/右
constexpr float kRingSweep = 5.f * kPi / 3.f;   // 300°，终点 60°（缺口右下端）
constexpr unsigned kCenterValueSize = 18;       // 罐心百分比 / 质量读数
}  // namespace Sch

Poly shifted(const Poly& p, sf::Vector2f o) {
    Poly q;
    q.reserve(p.size());
    for (const sf::Vector2f& v : p) q.push_back(v + o);
    return q;
}

void drawFilled(sf::RenderWindow& w, const Poly& p, sf::Color c) {
    if (p.size() < 3) return;
    sf::ConvexShape s(p.size());
    for (std::size_t i = 0; i < p.size(); ++i) s.setPoint(i, p[i]);
    s.setFillColor(c);
    s.setOutlineThickness(0.f);
    w.draw(s);
}

// 环形仪表：从 a0 起顺时针（屏幕 y 向下）扫 sweep 弧度，在内外半径之间填充
void drawRingArc(sf::RenderWindow& w, sf::Vector2f c, float outerR, float innerR,
                 float a0, float sweep, sf::Color col) {
    if (sweep <= 0.f || outerR <= innerR || innerR < 0.f) return;
    constexpr float kSegsPerTurn = 72.f;
    const int n = std::max(1, static_cast<int>(
        std::ceil(sweep / (2.f * Sch::kPi) * kSegsPerTurn)));
    sf::VertexArray va(sf::PrimitiveType::TriangleStrip,
                       static_cast<std::size_t>(2 * (n + 1)));
    for (int i = 0; i <= n; ++i) {
        const float a = a0 + sweep * static_cast<float>(i) / static_cast<float>(n);
        const sf::Vector2f dir{std::cos(a), std::sin(a)};
        va[static_cast<std::size_t>(2 * i)]     = sf::Vertex{c + dir * outerR, col};
        va[static_cast<std::size_t>(2 * i + 1)] = sf::Vertex{c + dir * innerR, col};
    }
    w.draw(va);
}

std::string pctText(float fraction) {
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%.1f%%",
                  std::clamp(fraction, 0.f, 1.f) * 100.f);
    return std::string(buf);
}

void drawLine(sf::RenderWindow& w, sf::Vector2f a, sf::Vector2f b, float thickness,
              sf::Color c) {
    const sf::Vector2f d = b - a;
    const float len = std::sqrt(d.x * d.x + d.y * d.y);
    if (len < 1e-3f) return;
    const sf::Vector2f n{-d.y / len * thickness * 0.5f, d.x / len * thickness * 0.5f};
    sf::VertexArray va(sf::PrimitiveType::Triangles);
    va.append(sf::Vertex{a + n, c});
    va.append(sf::Vertex{a - n, c});
    va.append(sf::Vertex{b + n, c});
    va.append(sf::Vertex{b + n, c});
    va.append(sf::Vertex{a - n, c});
    va.append(sf::Vertex{b - n, c});
    w.draw(va);
}

void drawArrowHead(sf::RenderWindow& w, sf::Vector2f tip, sf::Vector2f dir,
                   float length, float halfW, sf::Color c) {
    const float len = std::sqrt(dir.x * dir.x + dir.y * dir.y);
    if (len < 1e-3f) return;
    const sf::Vector2f d = dir / len;
    const sf::Vector2f n{-d.y, d.x};
    const sf::Vector2f base = tip - d * length;
    sf::VertexArray va(sf::PrimitiveType::Triangles);
    va.append(sf::Vertex{tip, c});
    va.append(sf::Vertex{base + n * halfW, c});
    va.append(sf::Vertex{base - n * halfW, c});
    w.draw(va);
}

void drawFlowArrow(sf::RenderWindow& w, sf::Vector2f a, sf::Vector2f b,
                   bool flowing, sf::Color c) {
    const float thick = flowing ? 1.5f : 1.f;
    drawLine(w, a, b, thick, c);
    drawArrowHead(w, b, b - a, 7.f, 4.f, c);
}

void putLeft(sf::RenderWindow& w, TextRender& t, const std::string& s, sf::Vector2f p) {
    t.setText(s);
    t.setLeftCentered(p);
    t.draw(w);
}

void putCenter(sf::RenderWindow& w, TextRender& t, const std::string& s, sf::Vector2f p) {
    t.setText(s);
    t.setCentered(p);
    t.draw(w);
}

}  // namespace

PropulsionSchematic::PropulsionSchematic() {
    for (TextRender* t : {&m_deutLabel, &m_waterLabel}) {
        t->setCharacterSize(Sch::kLabelSize);
        t->setLetterSpacing(Sch::kLabelTrack);
        t->setColor(paper(Palette::A_LABEL));
    }
    m_reactorLabel.setCharacterSize(Sch::kLabelSize);
    m_reactorLabel.setLetterSpacing(Sch::kLabelTrack);
    m_reactorLabel.setColor(inkC());
    m_nozzleLabel.setCharacterSize(Sch::kLabelSize);
    m_nozzleLabel.setLetterSpacing(Sch::kLabelTrack);
    m_nozzleLabel.setColor(inkC());
    for (TextRender* t : {&m_thrustValue, &m_veValue}) {
        t->setCharacterSize(Sch::kNozzleValueSize);
        t->setColor(inkC());
    }
    m_powerValue.setCharacterSize(Sch::kValueSize);
    m_powerValue.setColor(inkC());
    for (TextRender* t : {&m_deutValue, &m_waterValue}) {
        t->setCharacterSize(Sch::kCenterValueSize);
        t->setColor(paper(Palette::A_EMPH));
    }
    for (TextRender* t : {&m_deutFlowText, &m_waterFlowText}) {
        t->setCharacterSize(Sch::kNoteSize);
        t->setColor(paper(Palette::A_LABEL));
    }
}

void PropulsionSchematic::bind(const TelemetrySnapshot& snap) {
    m_waterKg        = std::max(0.f, snap.propellant_kg);
    m_waterMaxKg     = std::max(0.f, snap.maxPropellant_kg);
    m_deutKg         = std::max(0.f, snap.fusionFuel_kg);
    m_deutMaxKg      = std::max(0.f, snap.maxFusionFuel_kg);
    m_waterFlow_kgs  = std::max(0.f, snap.waterFlow_kgs);
    m_deutFlow_kgs   = std::max(0.f, snap.deutFlow_kgs);
    m_fusionPower_MW = std::max(0.f, snap.fusionPower_MW);
    m_thrust_N       = std::max(0.f, snap.thrust_N);
    m_exhaustVel_mps = std::max(0.f, snap.exhaustVel_mps);
}

void PropulsionSchematic::setHoverAt(sf::Vector2f mouse, sf::Vector2f origin) {
    const sf::Vector2f p = mouse - origin;
    const float dx = p.x - Sch::kAxisX;
    const float dDeut = p.y - Sch::kDeutCy;
    const float dWater = p.y - Sch::kWaterCy;
    m_hoverDeut  = dx * dx + dDeut * dDeut <= Sch::kDeutR * Sch::kDeutR;
    m_hoverWater = dx * dx + dWater * dWater <= Sch::kWaterR * Sch::kWaterR;
}

void PropulsionSchematic::render(sf::RenderWindow& w, sf::Vector2f o) {
    using namespace Sch;
    const auto at = [o](float x, float y) { return sf::Vector2f{o.x + x, o.y + y}; };
    auto frac = [](float v, float maxV) {
        return (maxV > 0.f) ? std::clamp(v / maxV, 0.f, 1.f) : 0.f;
    };
    const float waterFrac = frac(m_waterKg, m_waterMaxKg);
    const float deutFrac  = frac(m_deutKg, m_deutMaxKg);
    const bool deutFlowing  = m_deutFlow_kgs > 0.f;
    const bool waterFlowing = m_waterFlow_kgs > 0.f;
    const bool plasmaOn     = m_fusionPower_MW > 0.f;

    const sf::Color stroke = paper(Palette::A_LABEL);
    const sf::Color dim    = paper(Palette::A_TRACE);
    const sf::Color liquid = paper(Palette::A_LABEL);

    // 氘：顶部球罐 → 左侧下行 → 反应堆左侧
    const float reactorCy = kReactorCy;
    const sf::Color deutC = deutFlowing ? stroke : dim;
    const float deutThick = deutFlowing ? 1.5f : 1.f;
    drawLine(w, at(kAxisX - kDeutR, kDeutCy), at(kDeutLineX, kDeutCy), deutThick, deutC);
    drawLine(w, at(kDeutLineX, kDeutCy), at(kDeutLineX, reactorCy), deutThick, deutC);
    const float reactorLeft = kAxisX - kReactorHalf - 2.f;
    drawLine(w, at(kDeutLineX, reactorCy), at(reactorLeft, reactorCy), deutThick, deutC);
    drawArrowHead(w, at(reactorLeft, reactorCy), {1.f, 0.f}, 7.f, 4.f, deutC);

    // 反应堆 → 喷嘴喉部（两者之间留出一个八边形边长的间距）
    drawFlowArrow(w, at(kAxisX, kReactorCy + kReactorHalf), at(kAxisX, kNozzleTop - 2.f),
                  plasmaOn, plasmaOn ? stroke : dim);

    // 水：中部球罐右侧 → 右侧下行 → 喷嘴右侧
    const sf::Color waterC = waterFlowing ? stroke : dim;
    const float waterThick = waterFlowing ? 1.5f : 1.f;
    const float takeDy = kWaterTakeY - kWaterCy;
    const float takeDx = std::sqrt(std::max(0.f, kWaterR * kWaterR - takeDy * takeDy));
    drawLine(w, at(kAxisX + takeDx, kWaterTakeY), at(kWaterLineX, kWaterTakeY),
             waterThick, waterC);
    drawLine(w, at(kWaterLineX, kWaterTakeY), at(kWaterLineX, kWaterInjectY),
             waterThick, waterC);
    const float tInject = std::clamp((kWaterInjectY - kNozzleTop) / kNozzleDepth, 0.f, 1.f);
    const float edgeX = kAxisX + kNozzleTopHalf + (kNozzleBottomHalf - kNozzleTopHalf) * tInject;
    const float tipX = edgeX + 3.f;
    drawLine(w, at(kWaterLineX, kWaterInjectY), at(tipX, kWaterInjectY), waterThick, waterC);
    drawArrowHead(w, at(tipX, kWaterInjectY), {-1.f, 0.f}, 7.f, 4.f, waterC);

    // 储罐：环形仪表（无边框，底部留缺口）；罐心常显名称，数值默认百分比，
    // 鼠标悬停该罐时改为 3 位有效数字的质量
    const sf::Color track = paper(Palette::A_SURFACE);
    {
        const sf::Vector2f wc = at(kAxisX, kWaterCy);
        drawRingArc(w, wc, kWaterR, kWaterR - kRingThick, kRingStart, kRingSweep, track);
        drawRingArc(w, wc, kWaterR, kWaterR - kRingThick, kRingStart,
                    kRingSweep * waterFrac, liquid);
        putCenter(w, m_waterLabel, "H2O", at(kAxisX, kWaterCy - 12.f));
        putCenter(w, m_waterValue,
                  m_hoverWater
                      ? outputFormat::numFormat(m_waterKg, "kg", outputFormat::Style::Prefix, 3)
                      : pctText(waterFrac),
                  at(kAxisX, kWaterCy + 9.f));
    }
    {
        const sf::Vector2f dc = at(kAxisX, kDeutCy);
        drawRingArc(w, dc, kDeutR, kDeutR - kRingThick, kRingStart, kRingSweep, track);
        drawRingArc(w, dc, kDeutR, kDeutR - kRingThick, kRingStart,
                    kRingSweep * deutFrac, liquid);
        putCenter(w, m_deutLabel, "DEUT", at(kAxisX, kDeutCy - 12.f));
        putCenter(w, m_deutValue,
                  m_hoverDeut
                      ? outputFormat::numFormat(m_deutKg, "kg", outputFormat::Style::Prefix, 3)
                      : pctText(deutFrac),
                  at(kAxisX, kDeutCy + 9.f));
    }

    // 反应堆：八边形（与舰船 Oct 模块同一切角方向）
    {
        const float cx = kAxisX, cy = kReactorCy, h = kReactorHalf, a = kOctFlatHalf;
        const Poly reactor = shifted(
            Poly{{cx - a, cy - h}, {cx + a, cy - h}, {cx + h, cy - a}, {cx + h, cy + a},
                 {cx + a, cy + h}, {cx - a, cy + h}, {cx - h, cy + a}, {cx - h, cy - a}},
            o);
        drawFilled(w, reactor, liquid);
    }

    // 喷口：等腰梯形，上底/斜率不变、底边加长到原先 1.6 倍
    {
        const float y0 = kNozzleTop, y1 = kNozzleTop + kNozzleDepth;
        const Poly nozzle = shifted(
            Poly{{kAxisX - kNozzleTopHalf, y0}, {kAxisX + kNozzleTopHalf, y0},
                 {kAxisX + kNozzleBottomHalf, y1}, {kAxisX - kNozzleBottomHalf, y1}},
            o);
        drawFilled(w, nozzle, liquid);
    }

    // 数值与标签
    putCenter(w, m_reactorLabel, "REACTOR", at(kAxisX, 260.f));
    putCenter(w, m_powerValue,
              outputFormat::numFormat(m_fusionPower_MW * 1e6f, "W",
                                      outputFormat::Style::Prefix),
              at(kAxisX, 289.f));

    m_deutFlowText.setColor(deutFlowing ? paper(Palette::A_EMPH) : paper(Palette::A_LABEL));
    putLeft(w, m_deutFlowText,
            "DEUT " + outputFormat::numFormat(m_deutFlow_kgs, "kg/s",
                                               outputFormat::Style::Prefix, 3),
            at(110.f, kDeutCy - 16.f));
    m_waterFlowText.setColor(waterFlowing ? paper(Palette::A_EMPH) : paper(Palette::A_LABEL));
    putLeft(w, m_waterFlowText,
            "H2O " + outputFormat::numFormat(m_waterFlow_kgs, "kg/s",
                                              outputFormat::Style::Prefix, 3),
            at(345.f, 163.f));

    // 喷管内黑字：顶部 NOZZLE 小标（同 REACTOR 样式），下方推力（N）与排气速度（m/s）两行
    putCenter(w, m_nozzleLabel, "NOZZLE", at(kAxisX, kNozzleLabelY));
    putCenter(w, m_thrustValue,
              outputFormat::numFormat(m_thrust_N, "N", outputFormat::Style::Prefix, 3),
              at(kAxisX, kThrustY));
    putCenter(w, m_veValue,
              outputFormat::numFormat(m_exhaustVel_mps, "m/s",
                                      outputFormat::Style::Prefix, 3),
              at(kAxisX, kVeY));
}
