#pragma once
#include <SFML/Graphics.hpp>

// ============================================================
// WidgetLayout — Widget 组件库的【出厂默认】样式
// ============================================================
// 这些是组件的默认值，不是业务配色：调用方随时可用
//   Button::setColors / slider::setBarColor / TextInput::setFillColor ...
// 覆盖它们（编辑器页、HUD 弹药面板都覆盖了一部分）。
// 单独成文件是为了把「组件默认值」与「业务配色」分开：
// 改组件观感只动这里，改某个界面的观感动各自的 layout。
// ============================================================
namespace WidgetLayout {

// ── TextRender 基础默认（调用方未显式设置时）──
inline const sf::Color TEXT_COLOR_DEFAULT(255, 255, 255, 255);
constexpr unsigned TEXT_SIZE_DEFAULT = 24;

// ── Button 默认三态 + 文本 ──
inline const sf::Color BUTTON_IDLE(60, 60, 60, 200);      // 常态
inline const sf::Color BUTTON_HOVER(100, 100, 100, 220);  // 悬停
inline const sf::Color BUTTON_PRESSED(40, 40, 40, 240);   // 按下
inline const sf::Color BUTTON_TEXT(255, 255, 255, 255);   // 按钮文字
constexpr unsigned BUTTON_TEXT_SIZE = 24;

// ── slider / LogBar 默认条色（参数化构造会传入自己的色覆盖）──
inline const sf::Color BAR_DEFAULT(255, 255, 255, 210);         // 血条
inline const sf::Color BAR_BACKING_DEFAULT(255, 255, 255, 45);  // 衬底

// ── TextInput 默认样式（边框/填充/文字；填充含 alpha，透明即不显示框）──
inline const sf::Color INPUT_BORDER(120, 140, 170, 220);
inline const sf::Color INPUT_FILL(20, 24, 32, 255);
inline const sf::Color INPUT_TEXT(230, 235, 245, 255);
constexpr float    INPUT_BORDER_THICKNESS = 2.f;
constexpr unsigned INPUT_TEXT_SIZE = 18;

} // namespace WidgetLayout
