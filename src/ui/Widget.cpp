#include "Widget.h"
#include "layout/DefaultLayout.h"  // 滑条/刻度配色统一在此
#include "outputFormat.h"
#include "Utility.h"  // getSharedFont()
#include <cmath>
#include <cstdio>
#include <algorithm>

using SliderText::LABEL_SIZE;
using SliderText::VALUE_SIZE;
using SliderText::LIMIT_SIZE;
using SliderText::TICK_SIZE;

namespace {
// 数值文本：有 unit 走 outputFormat（SI 前缀阶梯）；无 unit 用 %g（无量纲量，如节流阀 %）
std::string valueText(float value, float var, const char* unit, outputFormat::Style style) {
    if (unit != nullptr)
        return outputFormat::numFormat(value, unit, style, 4);
    char buf[16];
    if (std::fabs(var) < 1e-6f)
        std::snprintf(buf, sizeof(buf), "0");
    else
        std::snprintf(buf, sizeof(buf), "%g", var);
    return buf;
}

// ── 文字【垂直居中】的原点 y：固定行盒 = 行数 × 字号 × 0.5 ──
float fixedVCenterOriginY(const sf::Text& t) {
    const sf::String& s = t.getString();
    const unsigned lines = 1u + static_cast<unsigned>(std::count(s.begin(), s.end(), U'\n'));
    return static_cast<float>(lines) * static_cast<float>(t.getCharacterSize()) * 0.5f;
}
}  // namespace

TextRender::TextRender() : text(getSharedFont()) {
    text.setCharacterSize(WidgetLayout::TEXT_SIZE_DEFAULT);
    text.setFillColor(WidgetLayout::TEXT_COLOR_DEFAULT);
}

void TextRender::setText(const char* str) {
    setText(std::string(str ? str : ""));
}

void TextRender::setText(const std::string& str) {
    if (m_lastText == str) return;          // 同一内容不重排字形
    m_lastText = str;
    text.setString(sf::String::fromUtf8(m_lastText.begin(), m_lastText.end()));
}

void TextRender::setText(const sf::String& str) {
    const sf::U8String u8 = str.toUtf8();
    std::string utf8(reinterpret_cast<const char*>(u8.data()), u8.size());
    if (m_lastText == utf8) return;
    m_lastText = std::move(utf8);
    text.setString(str);
}

void TextRender::setPosition(const sf::Vector2f& pos) {
    text.setPosition(pos);
}

void TextRender::setCharacterSize(unsigned size) {
    if (m_lastSize == size) return;
    m_lastSize = size;
    text.setCharacterSize(size);
}

void TextRender::setColor(sf::Color color) {
    if (m_lastColor == color) return;
    m_lastColor = color;
    text.setFillColor(color);
}

void TextRender::setLetterSpacing(float factor) {
    text.setLetterSpacing(factor);
}

void TextRender::setLineSpacing(float factor) {
    text.setLineSpacing(factor);
}

void TextRender::setCentered(const sf::Vector2f& center) {
    const sf::FloatRect lb = text.getLocalBounds();
    text.setOrigin(sf::Vector2f(lb.position.x + lb.size.x * 0.5f,
                                fixedVCenterOriginY(text)));
    text.setPosition(center);
}

void TextRender::setLeftCentered(const sf::Vector2f& anchor) {
    const sf::FloatRect lb = text.getLocalBounds();
    text.setOrigin(sf::Vector2f(lb.position.x, fixedVCenterOriginY(text)));
    text.setPosition(anchor);
}

sf::FloatRect TextRender::getLocalBounds() const {
    return text.getLocalBounds();
}

float TextRender::clusterRightX(std::uint32_t cluster) const {
    for (const auto& g : text.getShapedGlyphs()) {
        if (g.cluster == cluster) return g.position.x + g.glyph.advance;
    }
    return text.getLocalBounds().size.x;  // fallback：无字形则取文本宽
}

void TextRender::draw(sf::RenderWindow& window) {
    window.draw(text);
}

Button::Button()
    : size(200.f, 50.f)
    , colorIdle(WidgetLayout::BUTTON_IDLE)
    , colorHover(WidgetLayout::BUTTON_HOVER)
    , colorPressed(WidgetLayout::BUTTON_PRESSED)
{
    background.setSize(size);
    background.setFillColor(colorIdle);

    label.setCharacterSize(WidgetLayout::BUTTON_TEXT_SIZE);
    label.setColor(WidgetLayout::BUTTON_TEXT);
}

void Button::setText(const std::string& str) {
    label.setText(str);
    label.setCentered(background.getPosition() + size / 2.f);
}

void Button::setPosition(const sf::Vector2f& pos) {
    background.setPosition(pos);
    label.setCentered(pos + size / 2.f);
}

void Button::setSize(const sf::Vector2f& s) {
    size = s;
    background.setSize(size);
    label.setCentered(background.getPosition() + size / 2.f);
}

void Button::setCallback(std::function<void()> callback) {
    onClick = std::move(callback);
}

void Button::setColors(sf::Color idle, sf::Color hover, sf::Color pressed) {
    colorIdle = idle;
    colorHover = hover;
    colorPressed = pressed;
    if (!hovered && !Button::pressed)
        background.setFillColor(colorIdle);
}

void Button::setGhost(bool on) {
    m_ghost = on;
    label.setLetterSpacing(1.08f);
    if (!m_ghost) {
        background.setOutlineThickness(0.f);
        label.setColor(WidgetLayout::BUTTON_TEXT);
        background.setFillColor(colorIdle);
    }
}

bool Button::isMouseOver(const sf::RenderWindow& window) const {
    sf::Vector2i mousePos = sf::Mouse::getPosition(window);
    // 用当前 active view 把像素坐标转换为世界坐标（适配 letterbox viewport）
    sf::Vector2f worldPos = window.mapPixelToCoords(mousePos);
    return background.getGlobalBounds().contains(worldPos);
}

bool Button::handleEvent(const sf::Event& event, const sf::RenderWindow& window) {
    hovered = isMouseOver(window);

    if (event.is<sf::Event::MouseButtonPressed>()) {
        const auto& mb = event.getIf<sf::Event::MouseButtonPressed>();
        if (mb->button == sf::Mouse::Button::Left && hovered) {
            pressed = true;
            background.setFillColor(colorPressed);
            return true;
        }
    }

    if (event.is<sf::Event::MouseButtonReleased>()) {
        const auto& mb = event.getIf<sf::Event::MouseButtonReleased>();
        if (mb->button == sf::Mouse::Button::Left) {
            if (pressed && hovered && onClick) {
                onClick();
            }
            pressed = false;
            background.setFillColor(hovered ? colorHover : colorIdle);
            return true;
        }
    }

    if (!pressed) {
        background.setFillColor(hovered ? colorHover : colorIdle);
    }

    return false;
}

void Button::render(sf::RenderWindow& window) {
    if (m_ghost) {
        const bool active = hovered || pressed;
        background.setFillColor(pressed ? colorPressed : (hovered ? colorHover
                                                                 : sf::Color::Transparent));
        background.setOutlineThickness(1.f);
        background.setOutlineColor(active ? colorHover : colorIdle);
        label.setColor(active ? m_textActive : m_textIdle);
    }
    window.draw(background);
    label.draw(window);
}

namespace {
constexpr float kDropItemH = 22.f;
}

void Dropdown::setPosition(const sf::Vector2f& pos) {
    m_pos = pos;
    m_bg.setPosition(pos);
    refreshLabel();
}

void Dropdown::setSize(const sf::Vector2f& size) {
    m_size = size;
    m_bg.setSize(size);
    refreshLabel();
}

void Dropdown::setOptions(std::vector<std::string> opts) {
    m_opts = std::move(opts);
    if (m_index < 0 || m_index >= static_cast<int>(m_opts.size()))
        m_index = m_opts.empty() ? -1 : 0;
    refreshLabel();
}

void Dropdown::setIndex(int i) {
    m_index = i;
    refreshLabel();
}

void Dropdown::refreshLabel() {
    const std::string cur = (m_index >= 0 && m_index < static_cast<int>(m_opts.size()))
                          ? m_opts[m_index] : std::string();
    m_label.setText(cur);
    m_label.setLeftCentered({m_pos.x + 6.f, m_pos.y + m_size.y * 0.5f});
}

sf::FloatRect Dropdown::btnRect() const {
    return sf::FloatRect(m_pos, m_size);
}

sf::FloatRect Dropdown::menuRect() const {
    return sf::FloatRect({m_pos.x, m_pos.y + m_size.y},
                         {m_size.x, kDropItemH * static_cast<float>(m_opts.size())});
}

int Dropdown::itemAt(sf::Vector2f p) const {
    const sf::FloatRect m = menuRect();
    if (!m.contains(p)) return -1;
    const int i = static_cast<int>((p.y - m.position.y) / kDropItemH);
    return (i >= 0 && i < static_cast<int>(m_opts.size())) ? i : -1;
}

bool Dropdown::handleEvent(const sf::Event& event, const sf::RenderWindow& window) {
    const sf::Vector2f mouse = window.mapPixelToCoords(sf::Mouse::getPosition(window));

    if (event.is<sf::Event::MouseMoved>()) {
        if (m_open) m_hover = itemAt(mouse);
        return m_open;
    }
    if (const auto* mb = event.getIf<sf::Event::MouseButtonPressed>()) {
        if (mb->button != sf::Mouse::Button::Left) return m_open;
        if (m_open) {
            const int it = itemAt(mouse);
            if (it >= 0) {
                m_index = it;
                refreshLabel();
                if (m_onPick) m_onPick(it);
            }
            m_open = false;
            return true;
        }
        if (btnRect().contains(mouse)) { m_open = true; m_hover = -1; return true; }
        return false;
    }
    if (event.is<sf::Event::KeyPressed>()) {
        if (m_open && event.getIf<sf::Event::KeyPressed>()->code == sf::Keyboard::Key::Escape) {
            m_open = false;
            return true;
        }
    }
    return m_open;
}

void Dropdown::render(sf::RenderWindow& window) {
    m_bg.setFillColor(m_open ? sf::Color(255, 255, 255, 16)
                             : sf::Color(255, 255, 255, 6));
    m_bg.setOutlineThickness(1.f);
    m_bg.setOutlineColor(sf::Color(255, 255, 255, m_open ? 100 : 46));
    m_label.setColor(sf::Color(237, 239, 242, 230));
    window.draw(m_bg);
    m_label.draw(window);
}

void Dropdown::renderMenu(sf::RenderWindow& window) {
    if (!m_open || m_opts.empty()) return;
    const sf::FloatRect m = menuRect();

    sf::RectangleShape bg({m.size.x, m.size.y});
    bg.setPosition(m.position);
    bg.setFillColor(sf::Color(8, 9, 11, 245));
    bg.setOutlineThickness(1.f);
    bg.setOutlineColor(sf::Color(255, 255, 255, 70));
    window.draw(bg);

    for (int i = 0; i < static_cast<int>(m_opts.size()); ++i) {
        const float iy = m.position.y + static_cast<float>(i) * kDropItemH;
        sf::RectangleShape row({m.size.x, kDropItemH});
        row.setPosition({m.position.x, iy});
        if (i == m_hover)      row.setFillColor(sf::Color(255, 255, 255, 30));
        else if (i == m_index) row.setFillColor(sf::Color(255, 255, 255, 12));
        else                   row.setFillColor(sf::Color::Transparent);
        window.draw(row);

        m_itemLabel.setText(m_opts[i]);
        m_itemLabel.setColor(i == m_hover ? sf::Color(237, 239, 242, 255)
                                : i == m_index ? sf::Color(237, 239, 242, 230)
                                               : sf::Color(237, 239, 242, 168));
        m_itemLabel.setLeftCentered({m.position.x + 6.f, iy + kDropItemH * 0.5f});
        m_itemLabel.draw(window);
    }
}

slider::slider()
    : minValue(0.f), maxValue(100.f), barWidth(200.f), barHeight(14.f),
      currentPercent(0.f), hasIndicator(false),
      labelText("-variable"), uppLimTxt("100%"), lowLimTxt("0%"),
      barColor(WidgetLayout::BAR_DEFAULT), backingColor(WidgetLayout::BAR_BACKING_DEFAULT),
      pendingColor(sf::Color::Transparent) {
    label.setText(labelText.c_str());
    uppLim.setText(uppLimTxt.c_str());
    lowLim.setText(lowLimTxt.c_str());
    initCommon();
}

slider::slider(float minV, float maxV, float initNum, float width, float height,
               std::string lab, std::string uLim, std::string lLim,
               bool hasInd, sf::Color barC, sf::Color backingC, sf::Color pendingC)
    : minValue(minV), maxValue(maxV), barWidth(width), barHeight(height),
      currentPercent(0.f), hasIndicator(hasInd),
      labelText(lab), uppLimTxt(uLim), lowLimTxt(lLim),
      barColor(barC), backingColor(backingC), pendingColor(pendingC) {
    if (maxValue > minValue)
        currentPercent = std::clamp((initNum - minValue) / (maxValue - minValue), 0.f, 1.f);
    label.setText(labelText.c_str());
    uppLim.setText(uppLimTxt.c_str());
    lowLim.setText(lowLimTxt.c_str());
    initCommon();
}

using namespace SliderGeom;

void slider::setPosition(const sf::Vector2f& newPos) {
    pos = newPos;
    label.setPosition(sf::Vector2f(pos.x + T0_LABEL_DX, pos.y + T0_LABEL_DY));
    lowLim.setPosition(sf::Vector2f(pos.x, pos.y + barHeight + T0_LIMIT_GAP));
    uppLim.setPosition(sf::Vector2f(pos.x + barWidth - T0_UPPER_INSET,
                                    pos.y + barHeight + T0_LIMIT_GAP));
    m_value.setPosition(sf::Vector2f(pos.x + barWidth + T0_VALUE_DX,
                                     pos.y + T0_VALUE_DY));
}

void slider::setBarColor(sf::Color c) { barColor = c; }

sf::FloatRect slider::hitRect() const {
    return sf::FloatRect({pos.x, pos.y - 12.f}, {barWidth, barHeight + 24.f});
}

bool slider::handleEvent(const sf::Event& event, const sf::Vector2f& mouse) {
    if (!m_draggable) return false;

    const auto valueAt = [&](float mx) {
        const float t = (barWidth > 0.f) ? std::clamp((mx - pos.x) / barWidth, 0.f, 1.f) : 0.f;
        return minValue + t * (maxValue - minValue);
    };

    if (const auto* mb = event.getIf<sf::Event::MouseButtonPressed>()) {
        if (mb->button == sf::Mouse::Button::Left && hitRect().contains(mouse)) {
            m_dragging = true;
            if (m_onChange) m_onChange(valueAt(mouse.x));
            return true;
        }
    }
    if (m_dragging) {
        if (event.is<sf::Event::MouseMoved>()) {
            if (m_onChange) m_onChange(valueAt(mouse.x));
            return true;
        }
        if (const auto* mr = event.getIf<sf::Event::MouseButtonReleased>()) {
            if (mr->button == sf::Mouse::Button::Left) { m_dragging = false; return true; }
        }
    }
    return false;
}

void slider::initCommon() {
    m_backing.setSize(sf::Vector2f(barWidth, barHeight));
    m_backing.setFillColor(backingColor);


    m_value.setCharacterSize(VALUE_SIZE);
    m_value.setColor(HUDLayout::SLIDER_VALUE);

    uppLim.setCharacterSize(LIMIT_SIZE);
    lowLim.setCharacterSize(LIMIT_SIZE);
    uppLim.setColor(HUDLayout::SLIDER_LIMIT);
    lowLim.setColor(HUDLayout::SLIDER_LIMIT);

    label.setCharacterSize(LABEL_SIZE);
    label.setColor(HUDLayout::SLIDER_LABEL);

    m_indicator.setPointCount(3);
    m_indicator.setPoint(0, sf::Vector2f(0.f, 0.f));
    m_indicator.setPoint(1, sf::Vector2f(-6.f, -10.f));
    m_indicator.setPoint(2, sf::Vector2f(6.f, -10.f));
    if (hasIndicator) {
        m_indicator.setFillColor(barColor);
        m_indicator.setOutlineThickness(0.f);
    } else {
        m_indicator.setFillColor(sf::Color::Transparent);
        m_indicator.setOutlineColor(barColor);
        m_indicator.setOutlineThickness(-2.f);
    }
}


void slider::render(sf::RenderWindow& window, float var, float pending,
                    float displayVal, const char* unit) {
        currentPercent = (maxValue > minValue)
            ? (var - minValue) / (maxValue - minValue) : 0.f;

    if (currentPercent < 0.f) currentPercent = 0.f;
    else if (currentPercent > 1.f) currentPercent = 1.f;

    const float fillW   = currentPercent * barWidth;
    const float fillEndX = pos.x + fillW;

    float pendBeg = 0.f, pendEnd = 0.f;
    bool  hasPend = false;
    if (pendingColor.a > 0 && pending != 0.f && maxValue > minValue) {
        float len = std::fabs(pending) / (maxValue - minValue) * barWidth;
        if (len > barWidth) len = barWidth;
        if (len > 0.5f) {
            float px = (pending > 0.f) ? fillEndX : (fillEndX - len);
            px = std::max(pos.x, px);
            px = std::min(pos.x + barWidth - len, px);
            if (px < pos.x + barWidth) { pendBeg = px; pendEnd = px + len; hasPend = true; }
        }
    }

    const float xEnd    = pos.x + barWidth;
    const float fillEnd = hasPend ? std::min(fillEndX, pendBeg) : fillEndX;
    const float backBeg = hasPend ? std::max(fillEndX, pendEnd) : fillEndX;

    if (fillEnd - pos.x > 0.5f) {
        m_fill.setSize(sf::Vector2f(fillEnd - pos.x, barHeight));
        m_fill.setFillColor(barColor);
        m_fill.setPosition(pos);
        window.draw(m_fill);
    }
    if (hasPend && pendEnd - pendBeg > 0.5f) {
        m_pending.setSize(sf::Vector2f(pendEnd - pendBeg, barHeight));
        m_pending.setFillColor(pendingColor);
        m_pending.setPosition(sf::Vector2f(pendBeg, pos.y));
        window.draw(m_pending);
    }
    if (xEnd - backBeg > 0.5f) {
        m_backing.setSize(sf::Vector2f(xEnd - backBeg, barHeight));
        m_backing.setFillColor(backingColor);
        m_backing.setPosition(sf::Vector2f(backBeg, pos.y));
        window.draw(m_backing);
    }

    {
        const sf::Color markCol = barColor;
        const float capLen = barHeight * 1.2f;
        const float capY   = pos.y - (capLen - barHeight) * 0.5f;
        m_capL.setSize({2.f, capLen});
        m_capL.setFillColor(markCol);
        m_capL.setPosition({pos.x - 1.f, capY});
        window.draw(m_capL);
        m_capR.setSize({2.f, capLen});
        m_capR.setFillColor(markCol);
        m_capR.setPosition({pos.x + barWidth - 1.f, capY});
        window.draw(m_capR);

        const float markTop = pos.y - 10.f;   // 指示三角高 10px
        m_current.setSize({2.f, pos.y + barHeight - markTop});
        m_current.setFillColor(markCol);
        m_current.setPosition({fillEndX - 1.f, markTop});
        window.draw(m_current);
    }

    m_indicator.setPosition(sf::Vector2f(fillEndX, pos.y));
    window.draw(m_indicator);

    m_value.setText(valueText(displayVal, var, unit, outputFormat::Style::Prefix));
    m_value.draw(window);

    label.draw(window);
    uppLim.draw(window);
    lowLim.draw(window);
}

void slider::render(sf::RenderWindow& window, float var) {
    render(window, var, 0.f, var, nullptr);   // 待发值=0 → 正常血条模式；无单位 → %g 显示
}


static std::string logBarTickLabel(int p) {
    return outputFormat::numFormat(std::pow(10.0, p), "", outputFormat::Style::Prefix);
}

LogBar::LogBar()
    : logMin(0), logMax(3), barWidth(200.f), barHeight(14.f),
      currentFrac(0.f), labelText("-variable"),
      barColor(WidgetLayout::BAR_DEFAULT), backingColor(WidgetLayout::BAR_BACKING_DEFAULT),
      hasIndicator(false) {
    label.setText(labelText.c_str());
    initCommon();
}

LogBar::LogBar(int logMin, int logMax, float width, float height,
               std::string lab, bool hasInd, sf::Color barC, sf::Color backingC)
    : logMin(logMin), logMax(logMax), barWidth(width), barHeight(height),
      currentFrac(0.f), labelText(lab),
      barColor(barC), backingColor(backingC), hasIndicator(hasInd) {
    label.setText(labelText.c_str());
    initCommon();
    for (int p = logMin; p <= logMax; ++p) {
        TextRender t;
        t.setText(logBarTickLabel(p));
        t.setCharacterSize(TICK_SIZE);
        t.setColor(HUDLayout::SLIDER_TICK_TEXT);
        m_tickTexts.push_back(std::move(t));
    }
}

void LogBar::setPosition(const sf::Vector2f& newPos) {
    pos = newPos;
    label.setPosition(sf::Vector2f(pos.x, pos.y - 32.f));
}

void LogBar::initCommon() {
    m_backing.setSize(sf::Vector2f(barWidth, barHeight));
    m_backing.setFillColor(backingColor);

    m_value.setCharacterSize(VALUE_SIZE);
    m_value.setColor(HUDLayout::SLIDER_VALUE);

    label.setCharacterSize(LABEL_SIZE);
    label.setColor(HUDLayout::LOGBAR_LABEL);

    m_tickLine.setSize(sf::Vector2f(1.f, 8.f));
    m_tickLine.setFillColor(HUDLayout::SLIDER_TICK_LINE);

    m_indicator.setPointCount(3);
    m_indicator.setPoint(0, sf::Vector2f(0.f, 0.f));
    m_indicator.setPoint(1, sf::Vector2f(-6.f, -10.f));
    m_indicator.setPoint(2, sf::Vector2f(6.f, -10.f));
    if (hasIndicator) {
        m_indicator.setFillColor(barColor);
        m_indicator.setOutlineThickness(0.f);
    } else {
        m_indicator.setFillColor(sf::Color::Transparent);
        m_indicator.setOutlineColor(barColor);
        m_indicator.setOutlineThickness(-2.f);
    }
}

void LogBar::render(sf::RenderWindow& window, float var, const char* unit,
                    outputFormat::Style style) {
    if (logMax > logMin) {
        float v = var;
        if (v <= 0.f) v = 1e-6f;   // 防 log10 未定义（负值/零钳底）
        currentFrac = (std::log10(v) - (float)logMin) / (float)(logMax - logMin);
    } else {
        currentFrac = 0.f;
    }
    if (currentFrac < 0.f) currentFrac = 0.f;
    else if (currentFrac > 1.f) currentFrac = 1.f;

    const float fillW = currentFrac * barWidth;

    if (fillW > 0.5f) {
        m_fill.setSize(sf::Vector2f(fillW, barHeight));
        m_fill.setFillColor(barColor);
        m_fill.setPosition(pos);
        window.draw(m_fill);
    }
    if (barWidth - fillW > 0.5f) {
        m_backing.setSize(sf::Vector2f(barWidth - fillW, barHeight));
        m_backing.setFillColor(backingColor);
        m_backing.setPosition(sf::Vector2f(pos.x + fillW, pos.y));
        window.draw(m_backing);
    }

    {
        const sf::Color markCol = barColor;
        const float capLen = barHeight * 1.2f;
        const float capY   = pos.y - (capLen - barHeight) * 0.5f;
        m_capL.setSize({2.f, capLen});
        m_capL.setFillColor(markCol);
        m_capL.setPosition({pos.x - 1.f, capY});
        window.draw(m_capL);
        m_capR.setSize({2.f, capLen});
        m_capR.setFillColor(markCol);
        m_capR.setPosition({pos.x + barWidth - 1.f, capY});
        window.draw(m_capR);

        const float markTop = pos.y - 10.f;
        m_current.setSize({2.f, pos.y + barHeight - markTop});
        m_current.setFillColor(markCol);
        m_current.setPosition({pos.x + fillW - 1.f, markTop});
        window.draw(m_current);
    }

    m_indicator.setPosition(sf::Vector2f(pos.x + fillW, pos.y));
    window.draw(m_indicator);

    const float range = (float)(logMax - logMin);
    for (int i = 0; i < (int)m_tickTexts.size(); ++i) {
        const float fx = ((float)(logMin + i) - (float)logMin) / range;
        const float tx = pos.x + fx * barWidth;
        m_tickLine.setPosition(sf::Vector2f(tx, pos.y + barHeight - 8.f));
        window.draw(m_tickLine);
        m_tickTexts[i].setCentered(sf::Vector2f(
            tx, pos.y + barHeight + 3.f + static_cast<float>(TICK_SIZE) * 0.5f));
        m_tickTexts[i].draw(window);
    }

    std::string valStr;
    if (unit == nullptr) {
        char buf[16];
        if (std::fabs(var) < 1e-6f)
            snprintf(buf, sizeof(buf), "0");
        else
            snprintf(buf, sizeof(buf), "%g", var);
        valStr = buf;
    } else {
        valStr = outputFormat::numFormat(var, unit, style, 4);
    }
    m_value.setText(valStr);
    m_value.setPosition(sf::Vector2f(pos.x + barWidth + 8.f, pos.y - 22.f));
    m_value.draw(window);

    label.draw(window);
}


TextInput::TextInput()
    : m_text(getSharedFont(), "", WidgetLayout::INPUT_TEXT_SIZE)
    , m_caretText(getSharedFont(), "_", WidgetLayout::INPUT_TEXT_SIZE)
{
    sf::Text probe(getSharedFont(), "Ag", WidgetLayout::INPUT_TEXT_SIZE);
    sf::FloatRect plb = probe.getLocalBounds();
    m_textTopOffset = plb.position.y;
    m_textHeight    = plb.size.y;

    m_text.setFillColor(m_textColor);
    m_caretText.setFillColor(m_textColor);
    m_box.setFillColor(m_fillColor);
    m_box.setOutlineColor(m_borderColor);
    m_box.setOutlineThickness(m_borderThickness);

    updateTextGeometry();
}

void TextInput::setBorderThickness(float thickness) {
    m_borderThickness = thickness;
    m_box.setOutlineThickness(m_borderThickness);
}

void TextInput::setBorderColor(sf::Color color) {
    m_borderColor = color;
    m_box.setOutlineColor(m_borderColor);
}

void TextInput::setFillColor(sf::Color color) {
    m_fillColor = color;
    m_box.setFillColor(m_fillColor);
}

void TextInput::setTextColor(sf::Color color) {
    m_textColor = color;
    m_text.setFillColor(m_textColor);
    m_caretText.setFillColor(m_textColor);
}

void TextInput::setCenter(const sf::Vector2f& center) {
    m_center = center;
    updateTextGeometry();
}

void TextInput::setSize(const sf::Vector2f& size) {
    m_size = size;
    updateTextGeometry();
}

void TextInput::setText(const std::string& str) {
    m_buffer = str;
    m_caret  = m_buffer.size();
    m_text.setString(sf::String::fromUtf8(m_buffer.begin(), m_buffer.end()));
    resetBlink();
    updateTextGeometry();
}

std::string TextInput::getText() const {
    return m_buffer;
}

void TextInput::setFocused(bool focused) {
    if (m_focused == focused) return;
    const bool wasFocused = m_focused;
    m_focused = focused;
    if (focused) {
        resetBlink();
    } else {
        m_caretVisible = false;
        if (wasFocused && m_onBlur) m_onBlur();
    }
}

void TextInput::setOnConfirm(std::function<void()> callback) {
    m_onConfirm = std::move(callback);
}

void TextInput::setOnBlur(std::function<void()> callback) {
    m_onBlur = std::move(callback);
}

bool TextInput::isMouseOver(const sf::RenderWindow& window) const {
    sf::Vector2i mousePos = sf::Mouse::getPosition(window);
    sf::Vector2f worldPos = window.mapPixelToCoords(mousePos);  // 适配 letterbox viewport
    return worldPos.x >= m_center.x - m_size.x * 0.5f &&
           worldPos.x <= m_center.x + m_size.x * 0.5f &&
           worldPos.y >= m_center.y - m_size.y * 0.5f &&
           worldPos.y <= m_center.y + m_size.y * 0.5f;
}

bool TextInput::handleEvent(const sf::Event& event, const sf::RenderWindow& window) {
    if (event.is<sf::Event::MouseButtonPressed>()) {
        const auto& mb = event.getIf<sf::Event::MouseButtonPressed>();
        if (mb->button == sf::Mouse::Button::Left) {
            const bool over = isMouseOver(window);
            if (over && !m_focused) { setFocused(true);  return true; }
            if (!over && m_focused) { setFocused(false); return true; }
            return false;
        }
    }

    if (!m_focused) return false;

    if (const auto* te = event.getIf<sf::Event::TextEntered>()) {
        if (te->unicode < 0x20 || te->unicode > 0x7e) return false;
        insertChar(static_cast<char>(te->unicode));
        return true;
    }

    if (const auto* kp = event.getIf<sf::Event::KeyPressed>()) {
        switch (kp->code) {
        case sf::Keyboard::Key::Left:
            if (m_caret > 0) { --m_caret; resetBlink(); updateTextGeometry(); }
            return true;
        case sf::Keyboard::Key::Right:
            if (m_caret < m_buffer.size()) { ++m_caret; resetBlink(); updateTextGeometry(); }
            return true;
        case sf::Keyboard::Key::Home:
            if (m_caret != 0) { m_caret = 0; resetBlink(); updateTextGeometry(); }
            return true;
        case sf::Keyboard::Key::End:
            if (m_caret != m_buffer.size()) { m_caret = m_buffer.size(); resetBlink(); updateTextGeometry(); }
            return true;
        case sf::Keyboard::Key::Backspace: eraseBeforeCaret(); return true;
        case sf::Keyboard::Key::Delete:    eraseAtCaret();    return true;
        case sf::Keyboard::Key::Enter:
            if (m_onConfirm) m_onConfirm();
            return true;
        case sf::Keyboard::Key::Escape:
            setFocused(false);
            return true;
        default:
            return false;
        }
    }

    return false;
}

void TextInput::insertChar(char c) {
    m_buffer.insert(m_buffer.begin() + static_cast<std::ptrdiff_t>(m_caret), c);
    ++m_caret;
    m_text.setString(sf::String::fromUtf8(m_buffer.begin(), m_buffer.end()));
    resetBlink();
    updateTextGeometry();
}

void TextInput::eraseBeforeCaret() {
    if (m_caret == 0) return;
    m_buffer.erase(m_caret - 1, 1);
    --m_caret;
    m_text.setString(sf::String::fromUtf8(m_buffer.begin(), m_buffer.end()));
    resetBlink();
    updateTextGeometry();
}

void TextInput::eraseAtCaret() {
    if (m_caret >= m_buffer.size()) return;
    m_buffer.erase(m_caret, 1);
    m_text.setString(sf::String::fromUtf8(m_buffer.begin(), m_buffer.end()));
    resetBlink();
    updateTextGeometry();
}

void TextInput::resetBlink() {
    m_blinkClock.restart();
    m_caretVisible = true;
}

float TextInput::caretLocalX() const {
    if (m_caret == 0) return 0.f;
    // 光标在 cluster(caret-1) 字形右缘：position.x + advance（含字距，直接来自 shaping）
    const auto& glyphs = m_text.getShapedGlyphs();
    for (const auto& g : glyphs) {
        if (g.cluster == m_caret - 1)
            return g.position.x + g.glyph.advance;
    }
    return m_text.getLocalBounds().size.x;  // fallback：无字形则取文本宽
}

void TextInput::updateTextGeometry() {
    m_box.setSize(m_size);
    m_box.setOrigin(m_size * 0.5f);
    m_box.setPosition(m_center);

    const sf::FloatRect lb = m_text.getLocalBounds();
    const float boxLeft    = m_center.x - m_size.x * 0.5f;
    m_text.setPosition(sf::Vector2f(boxLeft + kPadX - lb.position.x,
                                    m_center.y - m_textTopOffset - m_textHeight * 0.5f));

    m_caretText.setPosition(sf::Vector2f(m_text.getPosition().x + caretLocalX(),
                                         m_text.getPosition().y));
}

void TextInput::render(sf::RenderWindow& window) {
    window.draw(m_box);
    window.draw(m_text);

    if (m_focused) {
        m_caretVisible = (m_blinkClock.getElapsedTime().asMilliseconds() % 1000) < 500;
        if (m_caretVisible)
            window.draw(m_caretText);
    }
}
