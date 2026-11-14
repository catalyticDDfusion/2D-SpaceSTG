#pragma once
#include <SFML/Graphics.hpp>
#include "../../core/Palette.h"   // 色值真源

// ============================================================
// WidgetLayout — Widget 组件库的【出厂默认】样式
// ============================================================
namespace WidgetLayout {

inline const sf::Color TEXT_COLOR_DEFAULT = Palette::WHITE;
constexpr unsigned TEXT_SIZE_DEFAULT = 24;

inline const sf::Color BUTTON_IDLE    = Palette::alpha(Palette::WHITE, Palette::A_TRACE);  // 描边
inline const sf::Color BUTTON_HOVER   = Palette::WHITE;                                    // 悬停实底
inline const sf::Color BUTTON_PRESSED = Palette::alpha(Palette::WHITE, Palette::A_EMPH);   // 按下
inline const sf::Color BUTTON_TEXT        = Palette::WHITE;                 // 常态文字（纸白）
inline const sf::Color BUTTON_TEXT_ACTIVE = Palette::DARK_BASE;             // 悬停/按下文字（反黑）
constexpr unsigned BUTTON_TEXT_SIZE = 22;

inline const sf::Color BAR_DEFAULT         = Palette::alpha(Palette::WHITE, Palette::A_LABEL);   // 血条
inline const sf::Color BAR_BACKING_DEFAULT = Palette::alpha(Palette::WHITE, Palette::A_SURFACE); // 衬底

inline const sf::Color INPUT_BORDER = Palette::alpha(Palette::WHITE, Palette::A_LABEL);
inline const sf::Color INPUT_FILL   = Palette::INPUT_FILL;
inline const sf::Color INPUT_TEXT   = Palette::WHITE;
constexpr float    INPUT_BORDER_THICKNESS = 1.f;
constexpr unsigned INPUT_TEXT_SIZE = 18;

} // namespace WidgetLayout
