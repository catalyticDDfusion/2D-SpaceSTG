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

// ============================================================
// TextInput — 通用文本输入框组件
// ============================================================
// 中心定位（区别于 Button 的左上角）。样式全参数化（边框/填充/文字色，
// 填充色含 alpha，设透明即不显示框）。支持左右键/Home/End 移动插入位置、
// Backspace/Delete 删字符、Enter 触发 onConfirm、Esc 失焦。事件自管焦点：
// 点击框内激活，点框外自动失活，可调用方强制 setFocused()。
// ============================================================
class TextInput {
public:
    TextInput();

    // ── 样式 ──
    void setBorderThickness(float thickness);
    void setBorderColor(sf::Color color);
    void setFillColor(sf::Color color);      // 含 alpha：透明 = 不显示框
    void setTextColor(sf::Color color);

    // ── 几何（中心定位） ──
    void setCenter(const sf::Vector2f& center);
    void setSize(const sf::Vector2f& size);

    // ── 数据 ──
    void setText(const std::string& str);    // 预填，光标移末尾
    std::string getText() const;

    // ── 交互 ──
    void setFocused(bool focused);
    void setOnConfirm(std::function<void()> callback);  // Enter 触发
    void setOnBlur(std::function<void()> callback);     // 失焦时触发（点击外部 / Esc）
    bool handleEvent(const sf::Event& event, const sf::RenderWindow& window); // true=已消费

    void render(sf::RenderWindow& window);

private:
    bool isMouseOver(const sf::RenderWindow& window) const;
    float caretLocalX() const;               // 光标相对文本起点的 x
    void updateTextGeometry();               // 框/文本/光标位置重算
    void insertChar(char c);
    void eraseBeforeCaret();
    void eraseAtCaret();
    void resetBlink();                       // 重置闪烁相位（输入/移动光标后光标立即可见）

    std::string m_buffer;                    // 文本内容（可打印 ASCII）
    size_t m_caret = 0;                      // 插入位置（字符间隙下标）
    bool   m_focused = false;
    bool   m_caretVisible = false;

    sf::Text  m_text;                        // 内容文本
    sf::Text  m_caretText;                   // 下划线光标（独立 Text，可单独定位/闪烁）
    sf::Clock m_blinkClock;

    sf::RectangleShape m_box;                // 边框 + 填充
    sf::Vector2f m_center;
    sf::Vector2f m_size = sf::Vector2f(200.f, 40.f);
    float m_borderThickness = 2.f;
    sf::Color m_borderColor = sf::Color(120, 140, 170, 220);
    sf::Color m_fillColor   = sf::Color(20, 24, 32, 255);
    sf::Color m_textColor   = sf::Color(230, 235, 245, 255);

    std::function<void()> m_onConfirm;
    std::function<void()> m_onBlur;

    // ★ 字体度量（探针 "Ag" 测得，字体/字号固定后恒定）：文本 glyph box 相对
    // 文本起点的偏移，用于垂直居中。用常量而非实时 getLocalBounds()，保证空文本
    // /纯下行字母时垂直位置不跳变（否则光标会随文本内容上下跳动）。
    float m_textTopOffset = 0.f;
    float m_textHeight    = 0.f;

    static constexpr float kPadX = 8.f;      // 文本左内边距
};