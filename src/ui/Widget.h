#pragma once
#include <SFML/Graphics.hpp>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>
#include "outputFormat.h"
#include "layout/WidgetLayout.h"   // 组件默认样式（颜色/字号）都定义在这里

// ============================================================
// 滑条 / 对数条 字体尺寸常量（统一基准 = 线性滑动条）
// ============================================================
namespace SliderText {
    constexpr unsigned LABEL_SIZE = 20;   // 标签
    constexpr unsigned VALUE_SIZE = 17;   // 当前值
    constexpr unsigned LIMIT_SIZE = 14;   // 上下限文本（线性条）
    constexpr unsigned TICK_SIZE  = 14;   // 对数条刻度标签
}

// ============================================================
// 滑条几何偏移常量（文本锚点相对血条左上角 pos 的像素偏移）
// 按 type 分档：每档的 标签/上下限/当前值 位置独立定义
// ============================================================
namespace SliderGeom {
    // type == 0（HUD 纵向堆叠档）：标签悬于血条上方，数值在血条右端外
    constexpr float T0_LABEL_DX    = 0.f;     // 标签水平（与血条左缘对齐）
    constexpr float T0_LABEL_DY    = -32.f;   // 标签垂直（血条上方）
    constexpr float T0_LIMIT_GAP   = 3.f;     // 上下限距血条下缘
    constexpr float T0_UPPER_INSET = 46.f;    // 上限文本自血条右缘向内缩进（≈4字符宽）
    constexpr float T0_VALUE_DX    = 8.f;     // 数值距血条右缘
    constexpr float T0_VALUE_DY    = -22.f;   // 数值垂直（略高于血条上缘）

    // type == 1（行内档，AmmoPanel 用）：标签在血条左侧同行，数值与标签近同基线
    constexpr float T1_LABEL_DX    = -65.f;   // 标签整体左移至血条外
    constexpr float T1_LABEL_DY    = -10.f;
    constexpr float T1_LIMIT_GAP   = 1.f;
    constexpr float T1_UPPER_INSET = 46.f;
    constexpr float T1_VALUE_DX    = 8.f;
    constexpr float T1_VALUE_DY    = -8.f;
}

// 滑条文本/刻度颜色已统一至 HUDLayout（layout/DefaultLayout.h），此处不再定义。

// 通用的文字渲染基类
class TextRender {
protected:
    sf::Text text;
public:
    TextRender();

    // ── 文本内容（三种来源，重载；均按 UTF-8 解释）──
    void setText(const char* str);          // ★ 直达 sf::String，省掉一层 std::string 临时分配
    void setText(const std::string& str);   // std::string
    void setText(const sf::String& str);    // 已是 sf::String（输入框实时串）

    void setPosition(const sf::Vector2f& pos);
    void setCharacterSize(unsigned size);   // ★ 单独设置字号（默认 24，覆盖全局）
    void setColor(sf::Color color);         // ★ 单独设置颜色（默认纯白 255）

    // ── 变换（旋转 / 缩放）──
    // 旋转绕原点 ⇒ 与 setCentered/setLeftCentered 组合时轴心 = 字形盒中心/左缘。
    // 与对齐 API 的调用顺序无关：getLocalBounds 是局部包围盒（不含平移/旋转/缩放）。
    void setRotation(float degrees);                // ★ 绕原点旋转（度）
    void setScale(float factor);                    // ★ 等比缩放
    void setScale(const sf::Vector2f& factors);     // ★ 非等比缩放

    // ── 对齐 / 度量 ──
    void setCentered(const sf::Vector2f& center);  // ★ 按包围盒中心对齐到 center（取代各处 getLocalBounds+setOrigin 样板）
    void setLeftCentered(const sf::Vector2f& anchor);  // ★ 左缘贴合 anchor.x、字形盒垂直中心对齐 anchor.y（左对齐标题栏用）
    sf::FloatRect getLocalBounds() const;
    float clusterRightX(std::uint32_t cluster) const;  // 第 cluster 个码点字形的右缘 x（输入框光标定位）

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
    TextRender label;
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
    float minValue;
    float maxValue;
    float barWidth;      // 血条宽（横向）
    float barHeight;     // 血条高
    float currentPercent; // 0-1
    int type=0; // 排版，0默认，1小一号
    bool hasIndicator;  // 是否画指示三角（玩家可控量）
    float m_invLogRange = 1.f;  // ★ 指数档分母常量（构造时缓存）
    sf::Vector2f pos = sf::Vector2f(100.f, 100.f); // 位置（血条左上角）
    std::string labelText = "-variable"; // 标签文本
    std::string uppLimTxt = "100%"; // 0-max 上界文本
    std::string lowLimTxt = "0%";   // 0-max 下界文本
    sf::Color barColor;      // 血条色
    sf::Color backingColor;  // 衬底色（半透明）
    sf::Color pendingColor;  // 待发/目标条色（Transparent=不显示）
    TextRender label; // 标签
    TextRender uppLim; // 上界
    TextRender lowLim; // 下界
    TextRender m_value; // 当前值文本

    // 预建静态几何：render 只更新位置/尺寸
    sf::RectangleShape m_backing;   // 衬底
    sf::RectangleShape m_fill;      // 血条
    sf::RectangleShape m_pending;   // 待发/目标条
    sf::ConvexShape     m_indicator; // 指示三角

    void initCommon();  // 构造时初始化静态几何/文本

public:
    slider();// 默认构造函数
    slider(float minV, float maxV, float initNum, float width, float height,
           std::string lab, std::string uLim, std::string lLim, int t,
           bool hasInd, sf::Color barC, sf::Color backingC,
           sf::Color pendingC = sf::Color::Transparent);// 参数化构造函数
    void setPosition(const sf::Vector2f& pos);// 设置位置（血条左上角）
    void setBarColor(sf::Color c);  // 运行时改血条色（过载警示等）
    void render(sf::RenderWindow& window, float var);// 绘制血条（待发值=0，正常模式）
    void render(sf::RenderWindow& window, float var, float pending,
                float displayVal, const char* unit);// 重载：数值文本显示 displayVal（4位有效数字+前缀+单位）
};

// ============================================================
// LogBar — 对数条（宽跨度数值显示）
//   归一化：frac = (log10(val) - logMin) / (logMax - logMin)
//   区别于普通 slider：
//     - 无待发第三色、无指数轮廓（普通平顶矩形填充）
//     - 每跨一个数量级画一条刻度线，下方标注指数数值（可为负）
// ============================================================
class LogBar {
private:
    int logMin;         // 最小数量级（10 为底，可为负）
    int logMax;         // 最大数量级
    float barWidth;     // 血条宽（横向）
    float barHeight;    // 血条高
    float currentFrac;  // 0-1
    sf::Vector2f pos = sf::Vector2f(100.f, 100.f);
    std::string labelText = "-variable";
    sf::Color barColor;      // 血条色
    sf::Color backingColor;  // 衬底色（半透明）
    bool hasIndicator;       // 是否画指示三角（玩家可控量）
    TextRender label;        // 标签
    TextRender m_value;      // 当前值文本

    sf::RectangleShape m_backing;   // 衬底
    sf::RectangleShape m_fill;      // 血条
    sf::RectangleShape m_tickLine;  // 刻度线
    sf::ConvexShape     m_indicator; // 指示三角
    std::vector<TextRender> m_tickTexts;  // 每刻度一个量级标签（1/10/100/1k...，预建避免每帧分配）

    void initCommon();  // 构造时初始化静态几何/文本

public:
    LogBar();// 默认构造函数
    LogBar(int logMin, int logMax, float width, float height,
           std::string lab, bool hasInd, sf::Color barC, sf::Color backingC);// 参数化构造函数
    void setPosition(const sf::Vector2f& pos);// 设置位置（血条左上角）
    void render(sf::RenderWindow& window, float var, const char* unit,
                outputFormat::Style style = outputFormat::Style::Prefix);// 数值文本带单位（走 outputFormat）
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
    float m_borderThickness = WidgetLayout::INPUT_BORDER_THICKNESS;
    sf::Color m_borderColor = WidgetLayout::INPUT_BORDER;
    sf::Color m_fillColor   = WidgetLayout::INPUT_FILL;
    sf::Color m_textColor   = WidgetLayout::INPUT_TEXT;

    std::function<void()> m_onConfirm;
    std::function<void()> m_onBlur;

    // ★ 字体度量（探针 "Ag" 测得，字体/字号固定后恒定）：文本 glyph box 相对
    // 文本起点的偏移，用于垂直居中。用常量而非实时 getLocalBounds()，保证空文本
    // /纯下行字母时垂直位置不跳变（否则光标会随文本内容上下跳动）。
    float m_textTopOffset = 0.f;
    float m_textHeight    = 0.f;

    static constexpr float kPadX = 8.f;      // 文本左内边距
};