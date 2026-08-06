#pragma once
#include <SFML/Graphics.hpp>
#include <functional>
#include <string>

// 通用的文字渲染基类
class TextRender {
protected:
    sf::Text text;
public:
    TextRender();
    void setText(const char* str);   // ★ 直达 sf::String，省掉一层 std::string 临时分配
    void setPosition(const sf::Vector2f& pos);
    void draw(sf::RenderWindow& window);
};

// 通用 Button 组件
class Button {
public:
    Button();

    void setText(const std::string& str);
    void setPosition(const sf::Vector2f& pos);
    void setSize(const sf::Vector2f& size);
    void setCallback(std::function<void()> callback);
    void setColors(sf::Color idle, sf::Color hover, sf::Color pressed);

    // 返回 true 表示事件被消费
    bool handleEvent(const sf::Event& event, const sf::RenderWindow& window);

    void render(sf::RenderWindow& window);

private:
    bool isMouseOver(const sf::RenderWindow& window) const;

    sf::RectangleShape background;
    sf::Text label;
    sf::Vector2f size;
    std::function<void()> onClick;

    sf::Color colorIdle;
    sf::Color colorHover;
    sf::Color colorPressed;

    bool pressed = false;
    bool hovered = false;
};

class slider {
private:
    sf::Color color= sf::Color::White;    //颜色
    float minValue;
    float maxValue;
    float currentPercent; // 0-1
    float currentValue; // 实际数值(指数化或线性化后)
    float sliderWidth;
    float gradWidth=20.f; //刻度
    float lineThickness = 2.f; // 线粗细
    int type; // 0线性，1指数
    bool dragging = false;
    sf::Vector2f pos= sf::Vector2f(100.f, 100.f); // 位置
    std::string labelText= "-variable"; // 标签文本
    std::string uppLimTxt= "100%"; // 上界文本
    std::string lowLimTxt= "0%"; // 下界文本
    TextRender label; // 标签
    TextRender uppLim; // 上界
    TextRender lowLim; // 下界

    // ★ 指数档分母常量（构造时缓存，render 不再重算 log）
    float m_invLogRange = 1.f;

    // ★ 预建静态几何：render 只更新滑块位置，避免每帧重建形状对象
    sf::RectangleShape m_track;
    sf::RectangleShape m_gradRect;
    sf::RectangleShape m_boundRect;
    sf::CircleShape     m_knob;

    void buildStaticShapes();  // 构造时初始化静态几何
public:
    slider();// 默认构造函数
    slider(float minV, float maxV, float initNum, float width, float gradW, std::string lab, std::string uLim, std::string lLim, int t);// 参数化构造函数
    void setPosition(const sf::Vector2f& pos);// 设置位置
    void render(sf::RenderWindow& window, float var);// 绘制滑动条
};