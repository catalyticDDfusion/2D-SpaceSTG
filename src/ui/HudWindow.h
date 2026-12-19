#pragma once
#include <SFML/Graphics.hpp>
#include <functional>
#include <string>
#include "core/Panel.h"
#include "Widget.h"   // TextRender（标题文字）

// ============================================================
// HudWindow — 可折叠的卡片式信息窗
// ============================================================
class HudWindow {
public:
    explicit HudWindow(const sf::FloatRect& contentBase);

    Panel& panel() { return m_panel; }
    void setBase(const sf::FloatRect& base) { m_base = base; }   // 内容基区
    void setTitle(const std::string& title) { m_title = title; } // 标题栏文字
    bool isCollapsed() const { return m_collapsed; }   // 目标态：折叠时不占内容高度

    /// 内容区事件转发：展开态下把鼠标事件交给它；返回 true = 已消费（跳过折叠）。供窗口内的交互控件使用。
    using ContentEventSink = std::function<bool(const sf::Event&, sf::Vector2f)>;
    void setContentEventSink(ContentEventSink sink) { m_contentSink = std::move(sink); }

    bool handleEvent(const sf::Event& event, const sf::RenderWindow& window);
    void update(float dt);   // 推进折叠动画
    void render(sf::RenderWindow& window);

private:
    sf::FloatRect boxRect() const;        // 整框矩形（含折叠动画高度）
    sf::FloatRect titleBarRect() const;   // 标题栏矩形（框顶部）
    sf::FloatRect arrowRect() const;      // 斜切三角按钮命中区

    sf::FloatRect m_base;              // 内容基区
    Panel m_panel;

    std::string m_title;               // 标题栏文字（信息组名）
    bool  m_collapsed = false;         // 折叠目标态（动画朝它趋近）
    float m_foldT = 0.f;               // 折叠进度：0=展开 1=折叠

    TextRender m_titleText;            // 标题文字

    ContentEventSink m_contentSink;    // 内容区事件转发（可空）
};
