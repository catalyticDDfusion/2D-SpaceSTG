#pragma once
#include <SFML/Graphics.hpp>
#include <functional>
#include <string>
#include <vector>
#include "Widget.h"   // TextRender（菜单项文字）

// ============================================================
// RadialMenu — 放射式转盘菜单
// ============================================================
// 轴心在左，菜单项沿同一半径的圆弧往外展开（文字径向朝外）。
// 选中项吸附到 0°（水平向右）；键盘 ↑/↓ 或鼠标滚轮逐格。
// 粘性 = 阻尼弹簧吸附槽位 + 高亮随角度弹性跟随。
// 不环绕：选中索引夹在 [0, N-1]，两端停住。
//
// 纯自绘（TextRender 旋转/缩放 + 图元），不复用 Button（Button 不支持旋转）。
// 坐标 = 窗口像素（菜单用全窗 view）。
// ============================================================
class RadialMenu {
public:
    RadialMenu();

    // ── 内容 ──
    void addItem(const std::string& label, std::function<void()> onActivate);
    void clear();
    int  itemCount() const { return static_cast<int>(m_items.size()); }

    // ── 几何 / 选择 ──
    void setPivot(const sf::Vector2f& pivot) { m_pivot = pivot; }
    void setRadius(float radius) { m_radius = radius; }
    void setSlotDeg(float deg) { m_slotDeg = deg; }
    void setSelected(int index);
    int  selected() const { return m_selected; }

    // ── 每帧 ──
    void handleEvent(const sf::Event& event, const sf::RenderWindow& window);
    void update(float dt);
    void render(sf::RenderWindow& window);
    void layoutForWindow(const sf::RenderWindow& window);

private:
    struct Item {
        std::string label;
        std::function<void()> onActivate;
    };

    // item i 当前屏幕角（度）= (i - display) * slotDeg
    float itemAngleDeg(int i) const;
    sf::Vector2f itemPosition(int i) const;
    int  hitTest(const sf::Vector2i& pixel) const;
    void activate(int index);
    void step(int delta);

    std::vector<Item> m_items;

    sf::Vector2f m_pivot{140.f, 600.f};
    float m_radius  = 560.f;
    float m_slotDeg = 30.f;

    int   m_selected   = 0;      // 目标槽位（整数索引）
    float m_display    = 0.f;    // 显示索引（弹簧插值）
    float m_displayVel = 0.f;

    // 键盘边沿检测（防 OS 连发把一次按键当多格）
    bool m_upHeld    = false;
    bool m_downHeld  = false;
    bool m_enterHeld = false;

    TextRender m_text;  // 复用：逐项设字符串/旋转/缩放后绘制
};
