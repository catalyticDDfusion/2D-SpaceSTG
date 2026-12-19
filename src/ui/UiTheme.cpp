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

    sf::VertexArray bg(sf::PrimitiveType::TriangleStrip);
    bg.append(sf::Vertex{{0.f, 0.f}, kBackTop});
    bg.append(sf::Vertex{{size.x, 0.f}, kBackTop});
    bg.append(sf::Vertex{{0.f, size.y}, kBackBottom});
    bg.append(sf::Vertex{{size.x, size.y}, kBackBottom});
    window.draw(bg);

    if (!withGrid) return;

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

} // namespace UiTheme
