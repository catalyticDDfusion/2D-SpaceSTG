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