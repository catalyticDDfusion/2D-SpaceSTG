#pragma once
#include <SFML/Graphics.hpp>
#include "../core/Palette.h"
#include <algorithm>
#include <cstdint>

// ============================================================
// UiTheme — UI 共享视觉层
// ============================================================
// ★ UI 画布：菜单类页面统一用 1707×1067 的逻辑画布（= 2560×1600 @150% DPI），
//   由 canvasView() 整页放大到实际窗口 ⇒ 所有字号/间距只写一套，随分辨率等比缩放。
// ============================================================
namespace UiTheme {

inline constexpr float MARGIN_X = 88.f;
inline constexpr float MARGIN_Y = 64.f;
inline constexpr float DESIGN_H = 1067.f;   // 逻辑画布高（与实际窗口高之比 = 整页缩放）

// 逻辑画布尺寸 / 整页视图（宽随窗口比例变化，保证不拉伸）
// designH = 设计稿高度：菜单类 1067（= 2560×1600 @150%），编辑器 1200。
inline sf::Vector2f canvasSizeFor(const sf::RenderWindow& window, float designH) {
    const sf::Vector2u s = window.getSize();
    const float k = std::max(1.f, static_cast<float>(s.y) / std::max(designH, 1.f));
    return {static_cast<float>(s.x) / k, static_cast<float>(s.y) / k};
}
inline sf::View canvasViewFor(const sf::RenderWindow& window, float designH) {
    const sf::Vector2f c = canvasSizeFor(window, designH);
    sf::View v(sf::FloatRect({0.f, 0.f}, c));
    v.setViewport(sf::FloatRect({0.f, 0.f}, {1.f, 1.f}));
    return v;
}
inline sf::Vector2f canvasSize(const sf::RenderWindow& window) {
    return canvasSizeFor(window, DESIGN_H);
}
inline sf::View canvasView(const sf::RenderWindow& window) {
    return canvasViewFor(window, DESIGN_H);
}

inline sf::Color paper(std::uint8_t a = 255) { return Palette::alpha(Palette::WHITE, a); }
inline sf::Color danger(std::uint8_t a = 255) { return Palette::alpha(Palette::DANGER, a); }
inline sf::Color ink(std::uint8_t a = 255) { return Palette::alpha(Palette::DARK_BASE, a); }

void drawBackdrop(sf::RenderWindow& window, bool withGrid = true);

void drawHLine(sf::RenderWindow& window, float x0, float x1, float y,
               sf::Color color, float thickness = 1.f);
void drawVLine(sf::RenderWindow& window, float x, float y0, float y1,
               sf::Color color, float thickness = 1.f);

void drawCornerMarksIn(sf::RenderWindow& window, const sf::Vector2f& size, float inset,
                       float length, sf::Color color, float thickness = 1.f);
void drawCornerMarks(sf::RenderWindow& window, float inset, float length,
                     sf::Color color, float thickness = 1.f);

void drawPanel(sf::RenderWindow& window, const sf::FloatRect& rect,
               sf::Color fill, sf::Color border, float borderThickness = 1.f);

void drawRing(sf::RenderWindow& window, sf::Vector2f center, float radius,
              sf::Color color, float thickness = 1.f);

void drawRadialGlow(sf::RenderWindow& window, sf::Vector2f center, float radius,
                    sf::Color color, std::uint8_t aCenter);

void drawCrosshair(sf::RenderWindow& window, sf::Vector2f at, float arm,
                   float gap, sf::Color color, float thickness = 1.5f);

} // namespace UiTheme

