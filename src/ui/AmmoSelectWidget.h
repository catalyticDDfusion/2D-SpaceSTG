#pragma once
#include <SFML/Graphics.hpp>
#include <optional>
#include <string>
#include <vector>
#include "Widget.h"   // TextRender（组件库原语）

// ============================================================
// AmmoSelectWidget — 弹种切换 + 备弹显示（独立小组件）
// ============================================================
// 职责：接收通用数据（组 / 项 / 余量 / 容量 / 选中）→ 绘制 → 返回点击结果。
// ★ 不认识 TelemetrySnapshot：快照→本组件数据的翻译由调用方（GameUI）负责。
// ★ 屏幕锚定（与 Button/slider 同层）：不进 HudWindow 内容区 —— 那里点击会被拖拽抢走。
// 每组渲染 = 组标题 + 1 大条（选中项：名字 + 数目/总数 + 比例%）
//          + 1 行【并排】小条（其余项：名字在上、条在下，可点）。
// 小条宽度 = 组件宽 / 小条数（单条不超过组件宽的 SMALL_MAX_W_RATIO），条填充 = 余量/容量。
// 点小条 → handleEvent 返回该 (组, 项)，由调用方决定发什么指令。
// ============================================================
class AmmoSelectWidget {
public:
    struct Item {
        std::string name;    // 弹种名（显示用）
        std::string id;      // 调用方自用标识（组件不解释；导弹弹种 id 走这里）
        float ammo = 0.f;    // 当前余量
        float cap  = 0.f;    // 容量（上限）
    };
    struct Group {
        std::string title;         // 组标题（主炮 / 导弹 / CIWS）
        std::vector<Item> items;   // 全部候选项
        int selected = -1;         // 选中项下标（= 大条）；越界/负数 → 取首项
    };
    struct Pick { int group = -1; int item = -1; };   // 被点击的小条

    void setData(std::vector<Group> groups);          // 数据入口（同时重算布局/高度）
    void setPosition(const sf::Vector2f& pos);        // 组件左上角（屏幕坐标）
    void render(sf::RenderWindow& window);

    /// 返回被点击的小条；本次事件无点击 → nullopt（MouseMoved 用于刷新悬停高亮）。
    std::optional<Pick> handleEvent(const sf::Event& event,
                                    const sf::RenderWindow& window);

    float width()  const { return m_width; }
    float height() const { return m_height; }
    const Item* itemAt(int group, int item) const;    // 调用方取回 id 等

private:
    // 一条绘制行（组标题 / 大条 / 小条）
    struct Row {
        int   group = -1;
        int   item  = -1;
        int   slot  = -1;        // 可点击小条在 m_slots 的下标；-1 = 不可点
        bool  isTitle = false;
        bool  isBig   = false;
        float nameY = 0.f;       // 文字行 y（标题行 = 标题 y）
        float barY  = 0.f;       // 条 y
        float barH  = 0.f;       // 条高
        float barX  = 0.f;       // 条左缘（相对组件左缘）；大条 = 0
        float barW  = 0.f;       // 条宽；大条 = 组件宽
    };
    struct Slot { int group = -1, item = -1; sf::FloatRect rect; };

    void layout();               // 依据数据算行位置（组件坐标：左上角 = 原点）
    void drawBar(sf::RenderWindow& window, float x, float y, float w, float h,
                 float ratio, sf::Color fill);
    void drawText(sf::RenderWindow& window, const std::string& s, unsigned size,
                  sf::Color color, float x, float cy, bool rightAlign);
    int  slotAt(const sf::Vector2f& mouse) const;

    std::vector<Group> m_groups;
    std::vector<Row>   m_rows;
    std::vector<Slot>  m_slots;

    sf::Vector2f m_pos{0.f, 0.f};
    float m_width  = 0.f;
    float m_height = 0.f;
    int   m_hover  = -1;         // 悬停的小条（m_slots 下标）

    TextRender m_text;
    sf::RectangleShape m_backing;
    sf::RectangleShape m_fill;
};
