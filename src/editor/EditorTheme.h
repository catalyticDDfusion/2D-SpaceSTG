#pragma once
#include "../core/Palette.h"
#include "../ui/UiTheme.h"
#include <SFML/Graphics.hpp>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

// ============================================================
// EditorTheme — 编辑器页的共享视觉层
// ============================================================
// 设计语言与游戏主页一致：近黑底 + 纸白 ink + 单一信号红（危险/删除），
// 层次只靠 alpha 与字号；面板用发丝线，不用彩色底。
// ★ 编辑器沿用原始窗口像素坐标（画布命中/相机按像素算），这里只负责画背景与比例尺，
//   不引入 UiTheme 的 1707×1067 逻辑画布，避免坐标系二次缩放。
namespace EditorTheme {

inline sf::Color paper(std::uint8_t a = 255) { return Palette::alpha(Palette::WHITE, a); }
inline sf::Color danger(std::uint8_t a = 255) { return Palette::alpha(Palette::DANGER, a); }
// 选中态：比信号红淡一档，专用于“当前层/当前模块/当前甲片/当前页签”。
inline sf::Color select(std::uint8_t a = 255) { return sf::Color(255, 145, 135, a); }

inline const sf::Color PANEL_FILL(8, 9, 11, 205);      // 左栏 / 弹窗
inline const sf::Color PREVIEW_FILL(6, 7, 9, 255);     // 预览区底
inline const sf::Color INPUT_FILL(10, 11, 13, 255);

// 主页同款：竖向近黑渐变 + 极淡网格 + 四角角标
inline void drawBackdrop(sf::RenderWindow& window) {
    const sf::Vector2u s = window.getSize();
    const float w = static_cast<float>(s.x);
    const float h = static_cast<float>(s.y);
    if (w <= 0.f || h <= 0.f) return;

    sf::VertexArray bg(sf::PrimitiveType::TriangleStrip);
    bg.append(sf::Vertex{{0.f, 0.f}, sf::Color(10, 11, 14)});
    bg.append(sf::Vertex{{w, 0.f}, sf::Color(10, 11, 14)});
    bg.append(sf::Vertex{{0.f, h}, sf::Color(4, 5, 6)});
    bg.append(sf::Vertex{{w, h}, sf::Color(4, 5, 6)});
    window.draw(bg);

    constexpr float kGridStep = 96.f;
    sf::VertexArray grid(sf::PrimitiveType::Lines);
    for (float x = kGridStep; x < w; x += kGridStep) {
        const bool major = (static_cast<int>(std::lround(x / kGridStep)) % 4 == 0);
        const sf::Color c(255, 255, 255, major ? 12 : 7);
        grid.append(sf::Vertex{{x, 0.f}, c});
        grid.append(sf::Vertex{{x, h}, c});
    }
    for (float y = kGridStep; y < h; y += kGridStep) {
        const bool major = (static_cast<int>(std::lround(y / kGridStep)) % 4 == 0);
        const sf::Color c(255, 255, 255, major ? 12 : 7);
        grid.append(sf::Vertex{{0.f, y}, c});
        grid.append(sf::Vertex{{w, y}, c});
    }
    window.draw(grid);
}

inline void drawPanel(sf::RenderWindow& window, const sf::FloatRect& rect,
                      sf::Color fill, std::uint8_t borderA = 28) {
    UiTheme::drawPanel(window, rect, fill, paper(borderA), 1.f);
}

// 1 / 2 / 5 × 10^n 中选一个，使像素长度接近 targetPx。
inline float niceMeters(float pxPerM, float targetPx) {
    const float target = std::max(1e-4f, targetPx / std::max(pxPerM, 1e-6f));
    const float mag = std::pow(10.f, std::floor(std::log10(target)));
    const float n = target / mag;
    const float pick = (n >= 5.f) ? 5.f : (n >= 2.f ? 2.f : 1.f);
    return pick * mag;
}

inline std::string metersLabel(float m) {
    char buf[32];
    if (m >= 1.f)        std::snprintf(buf, sizeof(buf), "%.0f m", m);
    else if (m >= 0.1f)  std::snprintf(buf, sizeof(buf), "%.1f m", m);
    else                 std::snprintf(buf, sizeof(buf), "%.2f m", m);
    return buf;
}

// 比例尺主尺 + 两端刻度（不做箭头，保持主页的发丝线感）
inline void drawScaleBar(sf::RenderWindow& window, float x, float y, float lengthPx,
                         std::uint8_t alpha = 130) {
    if (lengthPx <= 0.f) return;
    const sf::Color c = paper(alpha);
    UiTheme::drawHLine(window, x, x + lengthPx, y, c, 1.f);
    UiTheme::drawVLine(window, x, y - 4.f, y + 4.f, c, 1.f);
    UiTheme::drawVLine(window, x + lengthPx, y - 4.f, y + 4.f, c, 1.f);
}

}  // namespace EditorTheme
