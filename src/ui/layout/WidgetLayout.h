#pragma once
#include <SFML/Graphics.hpp>
#include "../../core/Palette.h"   // 色值真源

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
inline const sf::Color TEXT_COLOR_DEFAULT = Palette::WHITE;
constexpr unsigned TEXT_SIZE_DEFAULT = 24;

// ── Button 默认三态 + 文本 ──
inline const sf::Color BUTTON_IDLE    = Palette::alpha(Palette::BTN_IDLE, Palette::A_LABEL);  // 常态
inline const sf::Color BUTTON_HOVER   = Palette::alpha(Palette::BTN_HOVER, Palette::A_EMPH);  // 悬停
inline const sf::Color BUTTON_PRESSED = Palette::alpha(Palette::BTN_PRESSED, Palette::A_EMPH); // 按下
inline const sf::Color BUTTON_TEXT    = sf::Color(255, 255, 255, 255);   // 按钮文字（纯白：Button 只用于非游戏内界面）
constexpr unsigned BUTTON_TEXT_SIZE = 24;

// ── slider / LogBar 默认条色（参数化构造会传入自己的色覆盖）──
inline const sf::Color BAR_DEFAULT         = Palette::alpha(Palette::WHITE, Palette::A_LABEL);   // 血条
inline const sf::Color BAR_BACKING_DEFAULT = Palette::alpha(Palette::WHITE, Palette::A_SURFACE); // 衬底

// ── TextInput 默认样式（边框/填充/文字；填充含 alpha，透明即不显示框）──
inline const sf::Color INPUT_BORDER = Palette::alpha(Palette::BORDER_BLUE_GRAY, Palette::A_EMPH);
inline const sf::Color INPUT_FILL   = Palette::INPUT_FILL;
inline const sf::Color INPUT_TEXT   = Palette::TITLE_GRAY;
constexpr float    INPUT_BORDER_THICKNESS = 2.f;
constexpr unsigned INPUT_TEXT_SIZE = 18;

// ── 竖滑条（屏幕下方功率/加力）：基色 = Palette::INSTRUMENT；值变化后 0.2s 内改强调色 ──
constexpr float        VSLIDER_FLASH_SECONDS = 0.2f;
inline const sf::Color VSLIDER_FLASH_COLOR   = Palette::alpha(Palette::INSTRUMENT, Palette::A_EMPH);  // 四档
inline const sf::Color VSLIDER_TEXT          = Palette::alpha(Palette::INSTRUMENT, Palette::A_LABEL); // 文字（默认三档）
inline const sf::Color VSLIDER_BAR           = Palette::alpha(Palette::INSTRUMENT, Palette::A_LABEL); // 条填充
inline const sf::Color VSLIDER_BACKING       = Palette::alpha(Palette::INSTRUMENT, Palette::A_SURFACE);// 条衬底
inline const sf::Color VSLIDER_PENDING       = Palette::INSTRUMENT;                                  // 待发/目标条
inline const sf::Color VSLIDER_LIMIT         = Palette::alpha(Palette::INSTRUMENT, Palette::A_TRACE); // 上下限（默认二档）

} // namespace WidgetLayout
