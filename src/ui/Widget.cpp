#include "Widget.h"
#include "Utility.h"  // getSharedFont()
#include <cmath>

TextRender::TextRender() : text(getSharedFont()) {
    text.setCharacterSize(24);
    text.setFillColor(sf::Color::White);
}

void TextRender::setText(const std::string& str) {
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
}

slider::slider(float minV, float maxV, float initNum, float width, float gradW, std::string lab, std::string uLim, std::string lLim, int t)
    : minValue(minV), maxValue(maxV), sliderWidth(width), gradWidth(gradW), labelText(lab), uppLimTxt(uLim), lowLimTxt(lLim), type(t) {
        if(t == 0) { //线性
            currentPercent = (initNum - minValue) / (maxValue - minValue);
            currentValue = initNum;
        } else { //指数
            currentPercent = std::log(initNum / minValue) / std::log(maxValue / minValue);
            currentValue = initNum;
        }
        //文本
        label.setPosition(pos + sf::Vector2f(-30.f, -20.f));
        label.setText(labelText);
        lowLim.setPosition(pos + sf::Vector2f(-30.f, sliderWidth + 5.f));
        lowLim.setText(lowLimTxt);
        uppLim.setPosition(pos + sf::Vector2f(-30.f, -5.f));
        uppLim.setText(uppLimTxt);

}
void slider::setPosition(const sf::Vector2f& newPos) {
    pos = newPos;
    label.setPosition(pos + sf::Vector2f(-30.f, -20.f));
    lowLim.setPosition(pos + sf::Vector2f(-30.f, sliderWidth + 5.f));
    uppLim.setPosition(pos + sf::Vector2f(-30.f, -5.f));
}

void slider::render(sf::RenderWindow& window, float var) {
    // 根据 var 更新 currentPercent 和 currentValue
    if (type == 0) { //线性
        currentPercent = (var - minValue) / (maxValue - minValue);
        currentValue = var;
    } else { //指数
        currentPercent = std::log(var / minValue) / std::log(maxValue / minValue);
        currentValue = var;
    }

    // 背景滑轨（竖直矩形，可调粗细）
    sf::RectangleShape track(sf::Vector2f(lineThickness, sliderWidth));
    track.setOrigin(sf::Vector2f(lineThickness / 2.f, 0.f));
    track.setPosition(pos);
    track.setFillColor(color);
    window.draw(track);

    // 刻度线（水平矩形）
    constexpr float gradHalfLen = 3.f;
    sf::RectangleShape gradRect(sf::Vector2f(gradHalfLen * 2.f, lineThickness));
    gradRect.setOrigin(sf::Vector2f(-0.5f * gradHalfLen, lineThickness / 2.f));
    gradRect.setFillColor(color);
    for (float y = 0; y <= sliderWidth; y += gradWidth) {
        gradRect.setPosition(sf::Vector2f(0.f, y) + pos);
        window.draw(gradRect);
    }

    // 上下界刻度（更宽的水平矩形）
    constexpr float boundHalfLen = 5.f;
    sf::RectangleShape boundRect(sf::Vector2f(boundHalfLen * 2.f, lineThickness));
    boundRect.setOrigin(sf::Vector2f(boundHalfLen, lineThickness / 2.f));
    boundRect.setFillColor(color);

    boundRect.setPosition(sf::Vector2f(boundHalfLen, 0.f) + pos);
    window.draw(boundRect);

    boundRect.setPosition(sf::Vector2f(boundHalfLen, sliderWidth) + pos);
    window.draw(boundRect);

    // 滑块 — 空心三角形
    float sliderY = currentPercent * sliderWidth;
    sf::CircleShape knob(10.f, 3);
    knob.setFillColor(sf::Color::Transparent);
    knob.setOutlineColor(color);
    knob.setOutlineThickness(2.f);
    knob.setOrigin(sf::Vector2f(10.f, 10.f));
    knob.setPosition(sf::Vector2f(-15.f, sliderWidth-sliderY) + pos);
    knob.setRotation(sf::degrees(210.f));
    window.draw(knob);

    // 标签文本
    label.draw(window);
    uppLim.draw(window);
    lowLim.draw(window);
}