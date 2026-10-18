#include "Widget.h"
#include "layout/DefaultLayout.h"  // 滑条/刻度配色统一在此
#include "outputFormat.h"
#include "Utility.h"  // getSharedFont()
#include <cmath>
#include <cstdio>
#include <cstring>
#include <algorithm>

using SliderText::LABEL_SIZE;
using SliderText::VALUE_SIZE;
using SliderText::LIMIT_SIZE;
using SliderText::TICK_SIZE;

namespace {
// 数值文本：有 unit 走 outputFormat（SI 前缀阶梯）；无 unit 保留旧的 %g（无量纲量，如节流阀 %）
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
// ★ 不用 getLocalBounds() 的实测字形盒：带下伸部的串（"kg" 的 g）会把盒子撑大、
//   中心下移 ⇒ 同一行的文字被顶偏、排版错乱。固定行盒与字符串内容无关。
// ★ 水平方向仍取实测左缘（lb.position.x），宽度也要实测（横排图例靠它接值）。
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
    // 显式按 UTF-8 解释：sf::String(const char*) 走的是 ANSI 本地编码，中文会乱码
    text.setString(sf::String::fromUtf8(str, str + std::strlen(str)));
}

void TextRender::setText(const std::string& str) {
    text.setString(sf::String::fromUtf8(str.begin(), str.end()));
}

void TextRender::setText(const sf::String& str) {
    text.setString(str);
}

void TextRender::setPosition(const sf::Vector2f& pos) {
    text.setPosition(pos);
}

void TextRender::setCharacterSize(unsigned size) {
    text.setCharacterSize(size);
}

void TextRender::setColor(sf::Color color) {
    text.setFillColor(color);
}

void TextRender::setLetterSpacing(float factor) {
    text.setLetterSpacing(factor);
}

void TextRender::setLineSpacing(float factor) {
    text.setLineSpacing(factor);
}

void TextRender::setRotation(float degrees) {
    text.setRotation(sf::degrees(degrees));
}

void TextRender::setScale(float factor) {
    text.setScale(sf::Vector2f(factor, factor));
}

void TextRender::setScale(const sf::Vector2f& factors) {
    text.setScale(factors);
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
    // 字形按 cluster（码点下标）归组，取该码点字形的右缘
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
    label.setCentered(background.getPosition() + size / 2.f);   // 居中文字
}

void Button::setPosition(const sf::Vector2f& pos) {
    background.setPosition(pos);
    label.setCentered(pos + size / 2.f);
}

void Button::setSize(const sf::Vector2f& s) {
    size = s;
    background.setSize(size);
    label.setCentered(background.getPosition() + size / 2.f);   // 重新居中文字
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

    // 更新 hover 颜色
    if (!pressed) {
        background.setFillColor(hovered ? colorHover : colorIdle);
    }

    return false;
}

void Button::render(sf::RenderWindow& window) {
    if (m_ghost) {
        // 透明底 + 发丝描边；悬停 / 按下 → 纸白实底反黑
        const bool active = hovered || pressed;
        background.setFillColor(pressed ? colorPressed : (hovered ? colorHover
                                                                 : sf::Color::Transparent));
        background.setOutlineThickness(1.f);
        background.setOutlineColor(active ? colorHover : colorIdle);
        label.setColor(active ? WidgetLayout::BUTTON_TEXT_ACTIVE : WidgetLayout::BUTTON_TEXT);
    }
    window.draw(background);
    label.draw(window);
}

//------------------- Dropdown -------------------
namespace {
constexpr float kDropItemH = 20.f;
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
    m_label.setText(cur + "  v");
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
    m_bg.setFillColor(m_open ? sf::Color(60, 72, 94, 230) : sf::Color(28, 34, 46, 200));
    window.draw(m_bg);
    m_label.draw(window);
}

void Dropdown::renderMenu(sf::RenderWindow& window) {
    if (!m_open || m_opts.empty()) return;
    const sf::FloatRect m = menuRect();

    sf::RectangleShape bg({m.size.x, m.size.y});
    bg.setPosition(m.position);
    bg.setFillColor(sf::Color(18, 22, 32, 245));
    window.draw(bg);

    for (int i = 0; i < static_cast<int>(m_opts.size()); ++i) {
        const float iy = m.position.y + static_cast<float>(i) * kDropItemH;
        sf::RectangleShape row({m.size.x, kDropItemH});
        row.setPosition({m.position.x, iy});
        if (i == m_hover)      row.setFillColor(sf::Color(70, 92, 124, 235));
        else if (i == m_index) row.setFillColor(sf::Color(44, 54, 70, 210));
        else                   row.setFillColor(sf::Color::Transparent);
        window.draw(row);

        m_itemLabel.setText(m_opts[i]);
        m_itemLabel.setLeftCentered({m.position.x + 6.f, iy + kDropItemH * 0.5f});
        m_itemLabel.draw(window);
    }
}

//------------------- slider -------------------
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
    // 数值显示：血条右端外，略抬高于血条上缘
    m_value.setPosition(sf::Vector2f(pos.x + barWidth + T0_VALUE_DX,
                                     pos.y + T0_VALUE_DY));
}

void slider::setBarColor(sf::Color c) { barColor = c; }

// 拖动命中区：条矩形上下各加宽 12px（细条也能抓住）
sf::FloatRect slider::hitRect() const {
    return sf::FloatRect({pos.x, pos.y - 12.f}, {barWidth, barHeight + 24.f});
}

// 可拖动条：mouse = 内容空间坐标；返回 true = 本事件已消费（调用方不要再处理）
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

// 构造时预建静态几何（衬底/指示三角/当前值文本）
void slider::initCommon() {
    // 衬底矩形
    m_backing.setSize(sf::Vector2f(barWidth, barHeight));
    m_backing.setFillColor(backingColor);

    // 两端封口 + 当前位置标记：颜色在 render 里取当前条色（跟随条身 alpha/闪烁），
    // 长度/位置也按当前条高与值算。

    // 当前值文本
    m_value.setCharacterSize(VALUE_SIZE);
    m_value.setColor(HUDLayout::SLIDER_VALUE);

    // 上下限范围文本：较小字号 + 更淡的白（半透明，呼应衬底）
    uppLim.setCharacterSize(LIMIT_SIZE);
    lowLim.setCharacterSize(LIMIT_SIZE);
    uppLim.setColor(HUDLayout::SLIDER_LIMIT);
    lowLim.setColor(HUDLayout::SLIDER_LIMIT);

    // 标签：单独字号（默认，介于上下限与当前值之间）
    label.setCharacterSize(LABEL_SIZE);
    label.setColor(HUDLayout::SLIDER_LABEL);

    // 指示三角：等腰三角，顶角在血条上缘，指向下方
    // 玩家可控量(hasIndicator)=实心；被动量=空心（同构造）
    m_indicator.setPointCount(3);
    m_indicator.setPoint(0, sf::Vector2f(0.f, 0.f));     // 顶角（贴血条上缘）
    m_indicator.setPoint(1, sf::Vector2f(-6.f, -10.f));  // 左上
    m_indicator.setPoint(2, sf::Vector2f(6.f, -10.f));   // 右上
    if (hasIndicator) {
        m_indicator.setFillColor(barColor);
        m_indicator.setOutlineThickness(0.f);
    } else {
        m_indicator.setFillColor(sf::Color::Transparent);
        m_indicator.setOutlineColor(barColor);
        m_indicator.setOutlineThickness(-2.f);
    }
}

// 数值文本格式化：接入通用 outputFormat 模块（4位有效数字 + 前缀 + 单位）
//   - 单位=="kg" → numFormat 自动走质量专用阶梯 (ug/g/kg/t/Kt/Mt)
//   - 其它单位 → 通用阶梯 (u/无/K/M/G/T/P)，前缀后接单位

// 核心绘制：填充 / 待发 / 衬底【三段互斥】 → 指示三角 → 文本
void slider::render(sf::RenderWindow& window, float var, float pending,
                    float displayVal, const char* unit) {
    // 归一化 var → [0,1]
        currentPercent = (maxValue > minValue)
            ? (var - minValue) / (maxValue - minValue) : 0.f;

    // clamp 到 [0,1]：防 NaN / 越界绘制
    if (currentPercent < 0.f) currentPercent = 0.f;
    else if (currentPercent > 1.f) currentPercent = 1.f;

    const float fillW   = currentPercent * barWidth;
    const float fillEndX = pos.x + fillW;

    // ── 待发/目标条：先算出它占的区间（仅当可见且 pending != 0）──
    float pendBeg = 0.f, pendEnd = 0.f;
    bool  hasPend = false;
    if (pendingColor.a > 0 && pending != 0.f && maxValue > minValue) {
        float len = std::fabs(pending) / (maxValue - minValue) * barWidth;
        if (len > barWidth) len = barWidth;   // 不超过整条
        if (len > 0.5f) {
            float px = (pending > 0.f) ? fillEndX : (fillEndX - len); // 前向/后向
            // clamp 到条内
            px = std::max(pos.x, px);
            px = std::min(pos.x + barWidth - len, px);
            if (px < pos.x + barWidth) { pendBeg = px; pendEnd = px + len; hasPend = true; }
        }
    }

    // ★ 三段【互斥】绘制：填充 / 待发 / 衬底 各占各的区间，互不重叠 ——
    //   否则半透明色会被下层垫亮，alpha 档位就不等于观感。
    const float xEnd    = pos.x + barWidth;
    const float fillEnd = hasPend ? std::min(fillEndX, pendBeg) : fillEndX;   // 填充右缘
    const float backBeg = hasPend ? std::max(fillEndX, pendEnd) : fillEndX;   // 衬底左缘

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

    // 两端封口 + 当前位置标记（颜色取当前条色，跟随条身 alpha/闪烁）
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

    // 5. 指示三角（所有量都有；玩家可控=实心，被动=空心）
    m_indicator.setPosition(sf::Vector2f(fillEndX, pos.y));
    window.draw(m_indicator);

    // 6. 文本：当前值（固定在血条最右端）+ 0-max 范围
    m_value.setText(valueText(displayVal, var, unit, outputFormat::Style::Prefix));
    m_value.draw(window);

    label.draw(window);
    uppLim.draw(window);
    lowLim.draw(window);
}

void slider::render(sf::RenderWindow& window, float var) {
    render(window, var, 0.f, var, nullptr);   // 待发值=0 → 正常血条模式；无单位 → 旧 %g 显示
}

//------------------- LogBar -------------------

// 刻度标签：把指数 p 转成量级文本。直接委托 outputFormat::numFormat 的 Prefix 阶梯
//（u/m/K/M/G/T/P），保证与全 UI 数值显示同源：1/10/100/1k/10k/100k...，负指数 1m/10m/100m/1u...，
// 不再出现 0.0001 这类长串小数。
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
    // 预建每数量级刻度标签（量级文本，可为负）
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
    m_indicator.setPoint(0, sf::Vector2f(0.f, 0.f));     // 顶角（贴血条上缘）
    m_indicator.setPoint(1, sf::Vector2f(-6.f, -10.f));  // 左上
    m_indicator.setPoint(2, sf::Vector2f(6.f, -10.f));   // 右上
    if (hasIndicator) {
        m_indicator.setFillColor(barColor);
        m_indicator.setOutlineThickness(0.f);
    } else {
        m_indicator.setFillColor(sf::Color::Transparent);
        m_indicator.setOutlineColor(barColor);
        m_indicator.setOutlineThickness(-2.f);
    }
}

// 绘制：衬底 → 对数血条 → 指示三角 → 十年刻度(标注量级) → 文本
void LogBar::render(sf::RenderWindow& window, float var, const char* unit,
                    outputFormat::Style style) {
    // 对数归一化：frac = (log10(val) - logMin) / (logMax - logMin)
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

    // ★ 填充段与衬底段【互斥】：两段各占各的宽度，避免半透明填充被衬底垫亮。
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

    // 两端封口 + 当前位置标记（颜色取当前条色，与条身 alpha 同步）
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

    // 3. 指示三角
    m_indicator.setPosition(sf::Vector2f(pos.x + fillW, pos.y));
    window.draw(m_indicator);

    // 4. 刻度：每跨一个数量级一条。刻度线下端对齐血条下端（贴住条底），量级文字露在条外下方
    const float range = (float)(logMax - logMin);
    for (int i = 0; i < (int)m_tickTexts.size(); ++i) {
        const float fx = ((float)(logMin + i) - (float)logMin) / range;
        const float tx = pos.x + fx * barWidth;
        m_tickLine.setPosition(sf::Vector2f(tx, pos.y + barHeight - 8.f));
        window.draw(m_tickLine);
        // 标签水平居中于刻度线；中心再下移半个字高，保证整字露在血条下方（不与条重合）
        m_tickTexts[i].setCentered(sf::Vector2f(
            tx, pos.y + barHeight + 3.f + static_cast<float>(TICK_SIZE) * 0.5f));
        m_tickTexts[i].draw(window);
    }

    // 5. 文本：当前值（带单位则走 outputFormat）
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

//------------------- VSlider -------------------

using namespace SliderGeomV;

VSlider::VSlider()
    : minValue(0.f), maxValue(100.f), barWidth(16.f), barHeight(160.f),
      currentPercent(0.f), hasIndicator(false),
      labelText("-variable"), uppLimTxt("100%"), lowLimTxt("0%"),
      barColor(WidgetLayout::BAR_DEFAULT), backingColor(WidgetLayout::BAR_BACKING_DEFAULT),
      pendingColor(sf::Color::Transparent) {
    label.setText(labelText.c_str());
    uppLim.setText(uppLimTxt.c_str());
    lowLim.setText(lowLimTxt.c_str());
    m_value.setText("0");//正确获取中心
    initCommon();
}

VSlider::VSlider(float minV, float maxV, float initNum, float width, float height,
                 std::string lab, std::string uLim, std::string lLim,
                 bool hasInd, sf::Color barC, sf::Color backingC, sf::Color pendingC)
    : minValue(minV), maxValue(maxV), barWidth(width), barHeight(height),
      currentPercent(0.f), hasIndicator(hasInd),
      labelText(lab), uppLimTxt(uLim), lowLimTxt(lLim),
      barColor(barC), backingColor(backingC), pendingColor(pendingC) {
    label.setText(labelText.c_str());
    uppLim.setText(uppLimTxt.c_str());
    lowLim.setText(lowLimTxt.c_str());
    m_value.setText("0");   // 同上：值文本需在构造期有内容（origin 按当前文本算）
    initCommon();
}

// 构造时预建静态几何（衬底/指示三角/文本样式）
void VSlider::initCommon() {
    m_backing.setSize(sf::Vector2f(barWidth, barHeight));
    m_backing.setFillColor(backingColor);

    m_value.setCharacterSize(20);
    m_value.setLetterSpacing(1.1f);
    m_value.setColor(WidgetLayout::VSLIDER_TEXT);
    uppLim.setCharacterSize(13);
    lowLim.setCharacterSize(13);
    uppLim.setColor(WidgetLayout::VSLIDER_LIMIT);
    lowLim.setColor(WidgetLayout::VSLIDER_LIMIT);
    label.setCharacterSize(18);
    label.setLetterSpacing(1.7f);
    label.setColor(WidgetLayout::VSLIDER_TEXT);

    // 两端封口 + 当前位置标记（颜色/长度在 render 里取当前条色与值）

    // 指示三角：等腰三角，尖端贴条右缘、指向条内（向左）
    m_indicator.setPointCount(3);
    m_indicator.setPoint(0, sf::Vector2f(0.f, 0.f));            // 尖端
    m_indicator.setPoint(1, sf::Vector2f(TRI_LEN, -TRI_HALF));  // 右上
    m_indicator.setPoint(2, sf::Vector2f(TRI_LEN,  TRI_HALF));  // 右下
    if (hasIndicator) {
        m_indicator.setFillColor(barColor);
        m_indicator.setOutlineThickness(0.f);
    } else {
        m_indicator.setFillColor(sf::Color::Transparent);
        m_indicator.setOutlineColor(barColor);
        m_indicator.setOutlineThickness(-2.f);
    }
}

void VSlider::setPosition(const sf::Vector2f& p) {
    pos = p;
    // 左侧一列：三行文字左缘对齐成一列（列左缘 = 条左缘 − 列宽）
    const float leftX = pos.x - LEFT_COL_W;
    uppLim.setLeftCentered(sf::Vector2f(leftX + 15.f, pos.y +5.f));                                // 上缘 = 上限
    label .setLeftCentered(sf::Vector2f(leftX + 15.f, pos.y + 45.f));       // 中上 = 标识
    lowLim.setLeftCentered(sf::Vector2f(leftX + 15.f, pos.y + barHeight-5.f));                    // 下缘 = 下限
    m_value.setLeftCentered(sf::Vector2f(leftX + 15.f, pos.y - 20.f));
}

void VSlider::setBarColor(sf::Color c) { barColor = c; }

// 核心绘制：填充 / 待发 / 衬底【三段互斥】 → 指示三角 → 文本
void VSlider::render(sf::RenderWindow& window, float var, float pending,
                     float displayVal, const char* unit) {
    currentPercent = (maxValue > minValue)
        ? (var - minValue) / (maxValue - minValue) : 0.f;
    if (currentPercent < 0.f) currentPercent = 0.f;
    else if (currentPercent > 1.f) currentPercent = 1.f;

    const float fillH    = currentPercent * barHeight;
    const float fillTopY = pos.y + barHeight - fillH;   // 从底部向上长

    // 数值变化高亮：var 变了 → 0.2s 内条/三角/数值用强调色（首次渲染不触发）
    const float now = m_clock.getElapsedTime().asSeconds();
    if (m_hasLastVar && var != m_lastVar) m_flashUntil = now + WidgetLayout::VSLIDER_FLASH_SECONDS;
    m_hasLastVar = true;
    m_lastVar    = var;
    const bool fl = now < m_flashUntil;
    const sf::Color barCol = fl ? WidgetLayout::VSLIDER_FLASH_COLOR : barColor;

    // ── 待发/目标条：先算出它占的区间（正 = 自血条上端向上，负 = 向下）──
    const float bottom = pos.y + barHeight;
    float pendTop = 0.f, pendBot = 0.f;
    bool  hasPend = false;
    if (pendingColor.a > 0 && pending != 0.f && maxValue > minValue) {
        float len = std::fabs(pending) / (maxValue - minValue) * barHeight;
        if (len > barHeight) len = barHeight;
        if (len > 0.5f) {
            float py = (pending > 0.f) ? (fillTopY - len) : fillTopY;
            py = std::max(pos.y, py);
            py = std::min(pos.y + barHeight - len, py);
            if (py < bottom) { pendTop = py; pendBot = py + len; hasPend = true; }
        }
    }

    // ★ 三段【互斥】绘制：填充（底部）/ 待发 / 衬底（顶部）各占各的区间。
    const float fillTop = hasPend ? std::max(fillTopY, pendBot) : fillTopY;   // 填充上缘
    const float backBot = hasPend ? std::min(fillTopY, pendTop) : fillTopY;   // 衬底下缘

    if (bottom - fillTop > 0.5f) {
        m_fill.setSize(sf::Vector2f(barWidth, bottom - fillTop));
        m_fill.setFillColor(barCol);
        m_fill.setPosition(sf::Vector2f(pos.x, fillTop));
        window.draw(m_fill);
    }
    if (hasPend && pendBot - pendTop > 0.5f) {
        m_pending.setSize(sf::Vector2f(barWidth, pendBot - pendTop));
        m_pending.setFillColor(pendingColor);
        m_pending.setPosition(sf::Vector2f(pos.x, pendTop));
        window.draw(m_pending);
    }
    if (backBot - pos.y > 0.5f) {
        m_backing.setSize(sf::Vector2f(barWidth, backBot - pos.y));
        m_backing.setFillColor(backingColor);
        m_backing.setPosition(pos);
        window.draw(m_backing);
    }

    // 4. 两端封口 + 当前位置标记（颜色取当前条色 barCol，跟随闪烁/alpha）
    //    封口：垂直于竖条、长度 = 条宽 × 1.2，中心压在上下端点上。
    {
        const sf::Color markCol = barCol;
        const float capLen = barWidth * 1.2f;
        const float capX   = pos.x - (capLen - barWidth) * 0.5f;
        m_capT.setSize({capLen, 2.f});
        m_capT.setFillColor(markCol);
        m_capT.setPosition({capX, pos.y - 1.f});
        window.draw(m_capT);
        m_capB.setSize({capLen, 2.f});
        m_capB.setFillColor(markCol);
        m_capB.setPosition({capX, pos.y + barHeight - 1.f});
        window.draw(m_capB);

        // 从条左缘横穿到三角内部；右端会被随后绘制的三角压住
        const float markLen = barWidth + TRI_LEN * 0.6f;
        m_current.setSize({markLen, 2.f});
        m_current.setFillColor(markCol);
        m_current.setPosition({pos.x, fillTopY - 1.f});
        window.draw(m_current);
    }

    // 5. 指示三角（条右缘，尖端朝内）
    if (hasIndicator) m_indicator.setFillColor(barCol);
    else              m_indicator.setOutlineColor(barCol);
    m_indicator.setPosition(sf::Vector2f(pos.x + barWidth, fillTopY));
    window.draw(m_indicator);

    // 6. 文本
    m_value.setColor(fl ? WidgetLayout::VSLIDER_FLASH_COLOR : WidgetLayout::VSLIDER_TEXT);
    m_value.setText(valueText(displayVal, var, unit, outputFormat::Style::Prefix));
    m_value.draw(window);
    label.draw(window);
    // 上下限：平时二档，值变化时跟到三档
    const sf::Color limCol = fl ? WidgetLayout::VSLIDER_TEXT : WidgetLayout::VSLIDER_LIMIT;
    uppLim.setColor(limCol);
    lowLim.setColor(limCol);
    uppLim.draw(window);
    lowLim.draw(window);
}

void VSlider::render(sf::RenderWindow& window, float var) {
    render(window, var, 0.f, var, nullptr);
}

//------------------- TextInput -------------------
TextInput::TextInput()
    : m_text(getSharedFont(), "", WidgetLayout::INPUT_TEXT_SIZE)
    , m_caretText(getSharedFont(), "_", WidgetLayout::INPUT_TEXT_SIZE)
{
    // 测量字体度量（探针含完整大写/小写/下行字母，覆盖全部 ASCII 字形范围）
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
    m_caret  = m_buffer.size();  // 预填时光标移末尾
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
        if (wasFocused && m_onBlur) m_onBlur();   // 失焦回调（表单提交用）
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
    // 鼠标点击：框内聚焦 / 框外失焦（焦点自管，多框并存时天然只激活一个）
    if (event.is<sf::Event::MouseButtonPressed>()) {
        const auto& mb = event.getIf<sf::Event::MouseButtonPressed>();
        if (mb->button == sf::Mouse::Button::Left) {
            const bool over = isMouseOver(window);
            if (over && !m_focused) { setFocused(true);  return true; }
            if (!over && m_focused) { setFocused(false); return true; }
            return false;  // 未聚焦且点框外：与本框无关
        }
    }

    // 键盘事件只在聚焦时处理
    if (!m_focused) return false;

    if (const auto* te = event.getIf<sf::Event::TextEntered>()) {
        if (te->unicode < 0x20 || te->unicode > 0x7e) return false;  // 只收可打印 ASCII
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
    // 框：中心定位（outline 向尺寸外扩 thickness/2）
    m_box.setSize(m_size);
    m_box.setOrigin(m_size * 0.5f);
    m_box.setPosition(m_center);

    // 内容文本：左内边距 + 垂直居中（垂直用常量字体度量，避免空文本时跳变）
    const sf::FloatRect lb = m_text.getLocalBounds();
    const float boxLeft    = m_center.x - m_size.x * 0.5f;
    m_text.setPosition(sf::Vector2f(boxLeft + kPadX - lb.position.x,
                                    m_center.y - m_textTopOffset - m_textHeight * 0.5f));

    // 下划线光标：x = 文本起点 + 插入点偏移，左缘对齐插入点；y 与内容同基线（同字体字号）
    m_caretText.setPosition(sf::Vector2f(m_text.getPosition().x + caretLocalX(),
                                         m_text.getPosition().y));
}

void TextInput::render(sf::RenderWindow& window) {
    window.draw(m_box);
    window.draw(m_text);

    if (m_focused) {
        // 闪烁：500ms 可见 / 500ms 隐藏
        m_caretVisible = (m_blinkClock.getElapsedTime().asMilliseconds() % 1000) < 500;
        if (m_caretVisible)
            window.draw(m_caretText);
    }
}