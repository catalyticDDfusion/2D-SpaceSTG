#pragma once
#include <SFML/Graphics.hpp>
#include <functional>
#include <string>
#include <vector>
#include "Widget.h"

// ============================================================
// MenuList — 垂直索引菜单（2026-10 UI 重做的共享菜单控件）
// ============================================================
// 主菜单 / 选关 / 编辑器入口共用：
//   · 左列两位序号，右列菜单名，选中行 = 纸白实底 + 近黑反白文字；
//   · 选中高亮用指数缓动滑到新行（不是瞬间跳）；
//   · 悬停即选中、点击确认；键盘 ↑↓ / Enter / Space、滚轮也走同一条路径。
//
// 它是纯 UI 控件，不持有任何游戏状态：点击只调用构造时传入的回调。
// 坐标 = 窗口像素（菜单页已 setView 到全窗视图）。
// ============================================================
class MenuList {
public:
    void addItem(const std::string& label, std::function<void()> callback);
    void clear();

    int  selected() const { return m_selected; }
    void setSelected(int index);
    void step(int delta);

    // origin = 首行左上角；width = 整行宽；rowHeight = 行高（含行间距）
    void setGeometry(const sf::Vector2f& origin, float width, float rowHeight);
    void setTextSizes(unsigned labelSize, unsigned indexSize);
    void setShowIndex(bool show) { m_showIndex = show; }

    void update(float dt);
    void handleEvent(const sf::Event& event, const sf::RenderWindow& window);
    void render(sf::RenderWindow& window);

private:
    struct Item {
        std::string label;
        std::function<void()> onActivate;
        TextRender text;    // 标签
        TextRender index;   // 序号
    };

    void layoutItems();
    int  hitTest(const sf::Vector2f& point) const;
    void activate(int index);

    std::vector<Item> m_items;
    int   m_selected = 0;
    float m_hlY      = 0.f;      // 高亮行 y（动画量）
    bool  m_hlInit   = false;

    sf::Vector2f m_origin{0.f, 0.f};
    float        m_width     = 420.f;
    float        m_rowHeight = 64.f;
    unsigned     m_labelSize = 32;
    unsigned     m_indexSize = 12;
    bool         m_showIndex = false;   // 默认无序号：只有真正有顺序的列表才显式打开

    sf::RectangleShape m_highlight;
    sf::RectangleShape m_arrow;   // 选中行右侧的小方块（替代文字箭头，避免字体差异）

    bool m_upHeld = false, m_downHeld = false, m_enterHeld = false;
};
