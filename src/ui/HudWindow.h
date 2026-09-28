#pragma once
#include <SFML/Graphics.hpp>
#include <functional>
#include <string>
#include "core/Panel.h"
#include "Widget.h"   // TextRender（标题文字）

// ============================================================
// HudWindow — 可拖拽、可折叠的半透明信息窗
// ============================================================
// 顶部一条无边框装饰的标题栏（标题文字 + 右侧「锁 + 斜切三角」两个按钮），
// 下方装一组只读 Instrument。解锁时按住框内任意处拖动整块；点击三角折叠/展开；
// 点击锁切换「锁定/解锁」，锁定后不可拖动（默认锁定）。
// 折叠/展开带平滑动画：框高在「展开高 ⇄ 标题栏高」之间插值，内容用
// view viewport 裁剪到框内，动画期间不会露出框外。
class HudWindow {
public:
    explicit HudWindow(const sf::FloatRect& contentBase);

    Panel& panel() { return m_panel; }
    void setBase(const sf::FloatRect& base) { m_base = base; }   // 内容基区（未拖动）
    void setTitle(const std::string& title) { m_title = title; } // 标题栏文字
    /// 预设折叠态（初始化用：直接到位，不播放动画）
    void setCollapsed(bool collapsed);
    /// 预设锁定态（默认构造即锁定）
    void setLocked(bool locked) { m_locked = locked; }

    /// 内容区事件转发：展开态下，把鼠标事件换算到【内容坐标】（= 屏幕 − 拖动位移）后交给它。
    /// 返回 true = 已消费（跳过折叠/锁/拖拽等自身处理）。放在窗口内的交互控件靠它拿到事件
    /// （HudWindow 本身不收 CommandQueue，纯内部状态控件用它即可）。
    using ContentEventSink = std::function<bool(const sf::Event&, sf::Vector2f)>;
    void setContentEventSink(ContentEventSink sink) { m_contentSink = std::move(sink); }

    void handleEvent(const sf::Event& event, const sf::RenderWindow& window);
    void update(float dt);   // 推进折叠动画
    void render(sf::RenderWindow& window);

private:
    sf::FloatRect boxRect() const;        // 整框矩形（含拖动位移 + 折叠动画高度）
    sf::FloatRect titleBarRect() const;   // 标题栏矩形（框顶部）
    sf::FloatRect arrowRect() const;      // 斜切三角按钮命中区
    sf::FloatRect lockRect() const;       // 锁定按钮命中区
    void snapToEdges(const sf::RenderWindow& window);   // 拖动松手时吸附窗口边缘
    void drawLock(sf::RenderWindow& window) const;      // 绘制锁图标

    sf::FloatRect m_base;              // 内容基区
    sf::Vector2f m_offset{0.f, 0.f};   // 拖动位移
    Panel m_panel;

    std::string m_title;               // 标题栏文字（信息组名）
    bool  m_collapsed = false;         // 折叠目标态（动画朝它趋近）
    float m_foldT = 0.f;               // 折叠进度：0=展开 1=折叠
    bool  m_locked = true;             // 锁定态：true = 不可拖动（默认锁定）

    TextRender m_titleText;            // 标题文字
    sf::ConvexShape m_arrow;           // 右侧斜切三角（随折叠旋转）

    bool m_dragging = false;
    sf::Vector2f m_dragMouse{0.f, 0.f};

    ContentEventSink m_contentSink;    // 内容区事件转发（可空）
};
