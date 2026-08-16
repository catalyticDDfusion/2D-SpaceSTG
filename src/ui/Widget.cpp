#include "Widget.h"
#include "Utility.h"  // getSharedFont()
#include <cmath>

TextRender::TextRender() : text(getSharedFont()) {
    text.setCharacterSize(24);
    text.setFillColor(sf::Color::White);
}

void TextRender::setText(const char* str) {
    text.setString(str);
}

void TextRender::setPosition(const sf::Vector2f& pos) {
    text.setPosition(pos);
}

void TextRender::draw(sf::RenderWindow& window) {
    window.draw(text);
}

Button::Button()
    : label(getSharedFont())
    , size(200.f, 50.f)
    , colorIdle(sf::Color(60, 60, 60, 200))
    , colorHover(sf::Color(100, 100, 100, 220))
    , colorPressed(sf::Color(40, 40, 40, 240))
{
    background.setSize(size);
    background.setFillColor(colorIdle);

    label.setCharacterSize(24);
    label.setFillColor(sf::Color::White);
}

void Button::setText(const std::string& str) {
    label.setString(str);
    // 居中文字
    sf::FloatRect textBounds = label.getLocalBounds();
    label.setOrigin(sf::Vector2f(textBounds.position.x + textBounds.size.x / 2.f,
                                  textBounds.position.y + textBounds.size.y / 2.f));
    label.setPosition(background.getPosition() + size / 2.f);
}

void Button::setPosition(const sf::Vector2f& pos) {
    background.setPosition(pos);
    sf::FloatRect textBounds = label.getLocalBounds();
    label.setPosition(pos + size / 2.f);
}

void Button::setSize(const sf::Vector2f& s) {
    size = s;
    background.setSize(size);
    // 重新居中文字
    sf::FloatRect textBounds = label.getLocalBounds();
    label.setPosition(background.getPosition() + size / 2.f);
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
    window.draw(background);
    window.draw(label);
}

//------------------- slider -------------------
slider::slider()
    : minValue(0.f), maxValue(100.f), currentPercent(0.f), currentValue(0.f),
      sliderWidth(200.f), gradWidth(40.f), type(0) {
    buildStaticShapes();
}

slider::slider(float minV, float maxV, float initNum, float width, float gradW, std::string lab, std::string uLim, std::string lLim, int t)
    : minValue(minV), maxValue(maxV), sliderWidth(width), gradWidth(gradW), labelText(lab), uppLimTxt(uLim), lowLimTxt(lLim), type(t) {
        // ★ 指数档分母常量缓存（防 render 每帧重算 log）
        if (maxValue > minValue && minValue > 0.f)
            m_invLogRange = 1.f / std::log(maxValue / minValue);
        else
            m_invLogRange = 1.f;

        if(t == 0) { //线性
            currentPercent = (maxValue > minValue)
                ? (initNum - minValue) / (maxValue - minValue) : 0.f;
            currentValue = initNum;
        } else { //指数
            currentPercent = (minValue > 0.f)
                ? std::log(initNum / minValue) * m_invLogRange : 0.f;
            currentValue = initNum;
        }
        //文本
        label.setPosition(pos + sf::Vector2f(-30.f, -20.f));
        label.setText(labelText.c_str());
        lowLim.setPosition(pos + sf::Vector2f(-30.f, sliderWidth + 5.f));
        lowLim.setText(lowLimTxt.c_str());
        uppLim.setPosition(pos + sf::Vector2f(-30.f, -5.f));
        uppLim.setText(uppLimTxt.c_str());

        buildStaticShapes();
}
void slider::setPosition(const sf::Vector2f& newPos) {
    pos = newPos;
    label.setPosition(pos + sf::Vector2f(-30.f, -20.f));
    lowLim.setPosition(pos + sf::Vector2f(-30.f, sliderWidth + 5.f));
    uppLim.setPosition(pos + sf::Vector2f(-30.f, -5.f));
}

// 构造时预建静态几何（轨道/刻度/上下界/滑块），render 不再每帧重建形状对象
void slider::buildStaticShapes() {
    // 背景滑轨（竖直矩形，可调粗细）
    m_track.setSize(sf::Vector2f(lineThickness, sliderWidth));
    m_track.setOrigin(sf::Vector2f(lineThickness / 2.f, 0.f));
    m_track.setFillColor(color);

    // 刻度线（水平矩形）
    constexpr float gradHalfLen = 3.f;
    m_gradRect.setSize(sf::Vector2f(gradHalfLen * 2.f, lineThickness));
    m_gradRect.setOrigin(sf::Vector2f(-0.5f * gradHalfLen, lineThickness / 2.f));
    m_gradRect.setFillColor(color);

    // 上下界刻度（更宽的水平矩形）
    constexpr float boundHalfLen = 5.f;
    m_boundRect.setSize(sf::Vector2f(boundHalfLen * 2.f, lineThickness));
    m_boundRect.setOrigin(sf::Vector2f(boundHalfLen, lineThickness / 2.f));
    m_boundRect.setFillColor(color);

    // 滑块 — 空心三角形
    m_knob.setRadius(10.f);
    m_knob.setPointCount(3);
    m_knob.setFillColor(sf::Color::Transparent);
    m_knob.setOutlineColor(color);
    m_knob.setOutlineThickness(2.f);
    m_knob.setOrigin(sf::Vector2f(10.f, 10.f));
    m_knob.setRotation(sf::degrees(210.f));
}

void slider::render(sf::RenderWindow& window, float var) {
    // 根据 var 更新 currentPercent 和 currentValue
    if (type == 0) { //线性
        currentPercent = (maxValue > minValue)
            ? (var - minValue) / (maxValue - minValue) : 0.f;
        currentValue = var;
    } else { //指数
        currentPercent = (var > 0.f)
            ? std::log(var / minValue) * m_invLogRange : 0.f;
        currentValue = var;
    }
    // ★ clamp 到 [0,1]：防 NaN / 越界绘制（滑块滑出轨道）
    if (currentPercent < 0.f) currentPercent = 0.f;
    else if (currentPercent > 1.f) currentPercent = 1.f;

    // 背景滑轨
    m_track.setPosition(pos);
    window.draw(m_track);

    // 刻度线
    for (float y = 0; y <= sliderWidth; y += gradWidth) {
        m_gradRect.setPosition(sf::Vector2f(0.f, y) + pos);
        window.draw(m_gradRect);
    }

    // 上下界刻度
    constexpr float boundHalfLen = 5.f;
    m_boundRect.setPosition(sf::Vector2f(boundHalfLen, 0.f) + pos);
    window.draw(m_boundRect);
    m_boundRect.setPosition(sf::Vector2f(boundHalfLen, sliderWidth) + pos);
    window.draw(m_boundRect);

    // 滑块 — 空心三角形
    float sliderY = currentPercent * sliderWidth;
    m_knob.setPosition(sf::Vector2f(-15.f, sliderWidth - sliderY) + pos);
    window.draw(m_knob);

    // 标签文本
    label.draw(window);
    uppLim.draw(window);
    lowLim.draw(window);
}

//------------------- TextInput -------------------
TextInput::TextInput()
    : m_text(getSharedFont(), "", 24)
    , m_caretText(getSharedFont(), "_", 24)
{
    // 测量字体度量（探针含完整大写/小写/下行字母，覆盖全部 ASCII 字形范围）
    sf::Text probe(getSharedFont(), "Ag", 24);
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