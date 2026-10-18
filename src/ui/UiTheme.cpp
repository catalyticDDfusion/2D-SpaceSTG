#include "UiTheme.h"
#include <cmath>

namespace UiTheme {

namespace {
// 背景的两档近黑（竖向渐变：顶部略亮，底部沉下去）
constexpr sf::Color kBackTop(10, 11, 14);
constexpr sf::Color kBackBottom(4, 5, 6);
constexpr sf::Color kGrid(255, 255, 255, 8);
constexpr sf::Color kGridMajor(255, 255, 255, 14);
constexpr float     kGridStep = 96.f;
} // namespace

void drawBackdrop(sf::RenderWindow& window, bool withGrid) {
    const sf::Vector2f size = canvasSize(window);
    if (size.x <= 0.f || size.y <= 0.f) return;

    // ── 渐变底 ──
    sf::VertexArray bg(sf::PrimitiveType::TriangleStrip);
    bg.append(sf::Vertex{{0.f, 0.f}, kBackTop});
    bg.append(sf::Vertex{{size.x, 0.f}, kBackTop});
    bg.append(sf::Vertex{{0.f, size.y}, kBackBottom});
    bg.append(sf::Vertex{{size.x, size.y}, kBackBottom});
    window.draw(bg);

    if (!withGrid) return;

    // ── 极淡网格：普通线 + 每 4 格一条稍亮的参考线，一次 batch 画完 ──
    sf::VertexArray grid(sf::PrimitiveType::Lines);
    for (float x = kGridStep; x < size.x; x += kGridStep) {
        const bool major = (static_cast<int>(std::lround(x / kGridStep)) % 4 == 0);
        const sf::Color c = major ? kGridMajor : kGrid;
        grid.append(sf::Vertex{{x, 0.f}, c});
        grid.append(sf::Vertex{{x, size.y}, c});
    }
    for (float y = kGridStep; y < size.y; y += kGridStep) {
        const bool major = (static_cast<int>(std::lround(y / kGridStep)) % 4 == 0);
        const sf::Color c = major ? kGridMajor : kGrid;
        grid.append(sf::Vertex{{0.f, y}, c});
        grid.append(sf::Vertex{{size.x, y}, c});
    }
    window.draw(grid);
}

void drawHLine(sf::RenderWindow& window, float x0, float x1, float y,
               sf::Color color, float thickness) {
    if (x1 <= x0 || thickness <= 0.f) return;
    sf::RectangleShape line({x1 - x0, thickness});
    line.setPosition({x0, y - thickness * 0.5f});
    line.setFillColor(color);
    window.draw(line);
}

void drawVLine(sf::RenderWindow& window, float x, float y0, float y1,
               sf::Color color, float thickness) {
    if (y1 <= y0 || thickness <= 0.f) return;
    sf::RectangleShape line({thickness, y1 - y0});
    line.setPosition({x - thickness * 0.5f, y0});
    line.setFillColor(color);
    window.draw(line);
}

void drawCornerMarksIn(sf::RenderWindow& window, const sf::Vector2f& size, float inset,
                       float length, sf::Color color, float thickness) {
    const float w = size.x;
    const float h = size.y;
    if (length <= 0.f || w <= 0.f || h <= 0.f) return;

    drawHLine(window, inset, inset + length, inset, color, thickness);
    drawVLine(window, inset, inset, inset + length, color, thickness);

    drawHLine(window, w - inset - length, w - inset, inset, color, thickness);
    drawVLine(window, w - inset, inset, inset + length, color, thickness);

    drawHLine(window, inset, inset + length, h - inset, color, thickness);
    drawVLine(window, inset, h - inset - length, h - inset, color, thickness);

    drawHLine(window, w - inset - length, w - inset, h - inset, color, thickness);
    drawVLine(window, w - inset, h - inset - length, h - inset, color, thickness);
}

void drawCornerMarks(sf::RenderWindow& window, float inset, float length,
                     sf::Color color, float thickness) {
    drawCornerMarksIn(window,
                      sf::Vector2f(static_cast<float>(window.getSize().x),
                                   static_cast<float>(window.getSize().y)),
                      inset, length, color, thickness);
}

void drawPanel(sf::RenderWindow& window, const sf::FloatRect& rect,
               sf::Color fill, sf::Color border, float borderThickness) {
    if (rect.size.x <= 0.f || rect.size.y <= 0.f) return;
    sf::RectangleShape body(rect.size);
    body.setPosition(rect.position);
    body.setFillColor(fill);
    window.draw(body);

    if (borderThickness <= 0.f || border.a == 0) return;
    const float inset = borderThickness * 0.5f;
    drawHLine(window, rect.position.x, rect.position.x + rect.size.x,
              rect.position.y + inset, border, borderThickness);
    drawHLine(window, rect.position.x, rect.position.x + rect.size.x,
              rect.position.y + rect.size.y - inset, border, borderThickness);
    drawVLine(window, rect.position.x + inset, rect.position.y,
              rect.position.y + rect.size.y, border, borderThickness);
    drawVLine(window, rect.position.x + rect.size.x - inset, rect.position.y,
              rect.position.y + rect.size.y, border, borderThickness);
}

void drawRing(sf::RenderWindow& window, sf::Vector2f center, float radius,
              sf::Color color, float thickness) {
    if (radius <= 0.f) return;
    sf::CircleShape ring(radius);
    ring.setOrigin({radius, radius});
    ring.setPosition(center);
    ring.setFillColor(sf::Color::Transparent);
    ring.setOutlineThickness(thickness);
    ring.setOutlineColor(color);
    window.draw(ring);
}

void drawRadialGlow(sf::RenderWindow& window, sf::Vector2f center, float radius,
                    sf::Color color, std::uint8_t aCenter) {
    if (radius <= 0.f || aCenter == 0) return;

    // 20 圈 × 72 段：一次 Triangle 提交，菜单页每帧一次，成本可忽略。
    constexpr int RINGS = 20;
    constexpr int SEGS  = 72;
    sf::VertexArray va(sf::PrimitiveType::Triangles);
    va.resize(static_cast<std::size_t>(RINGS * SEGS * 6));

    const float step = 6.2831853f / static_cast<float>(SEGS);
    std::size_t v = 0;
    for (int r = 0; r < RINGS; ++r) {
        const float t0 = static_cast<float>(r) / RINGS;
        const float t1 = static_cast<float>(r + 1) / RINGS;
        const float r0 = radius * t0;
        const float r1 = radius * t1;
        // (1-t)^2 的径向衰减：中心最亮、边缘完全消失
        const auto a0 = static_cast<std::uint8_t>(aCenter * (1.f - t0) * (1.f - t0));
        const auto a1 = static_cast<std::uint8_t>(aCenter * (1.f - t1) * (1.f - t1));
        const sf::Color c0(color.r, color.g, color.b, a0);
        const sf::Color c1(color.r, color.g, color.b, a1);

        for (int s = 0; s < SEGS; ++s) {
            const float ang0 = step * static_cast<float>(s);
            const float ang1 = step * static_cast<float>(s + 1);
            const sf::Vector2f d0(std::cos(ang0), std::sin(ang0));
            const sf::Vector2f d1(std::cos(ang1), std::sin(ang1));

            const sf::Vector2f p00 = center + d0 * r0;
            const sf::Vector2f p01 = center + d1 * r0;
            const sf::Vector2f p10 = center + d0 * r1;
            const sf::Vector2f p11 = center + d1 * r1;

            va[v++] = sf::Vertex{p00, c0};
            va[v++] = sf::Vertex{p10, c1};
            va[v++] = sf::Vertex{p11, c1};

            va[v++] = sf::Vertex{p00, c0};
            va[v++] = sf::Vertex{p11, c1};
            va[v++] = sf::Vertex{p01, c0};
        }
    }
    window.draw(va);
}

void drawCrosshair(sf::RenderWindow& window, sf::Vector2f at, float arm,
                   float gap, sf::Color color, float thickness) {
    drawHLine(window, at.x - gap - arm, at.x - gap, at.y, color, thickness);
    drawHLine(window, at.x + gap, at.x + gap + arm, at.y, color, thickness);
    drawVLine(window, at.x, at.y - gap - arm, at.y - gap, color, thickness);
    drawVLine(window, at.x, at.y + gap, at.y + gap + arm, color, thickness);

    sf::RectangleShape dot({thickness, thickness});
    dot.setPosition({at.x - thickness * 0.5f, at.y - thickness * 0.5f});
    dot.setFillColor(color);
    window.draw(dot);
}

} // namespace UiTheme
