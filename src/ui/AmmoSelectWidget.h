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
//
// ★★ 【折叠 / 展开】交互：
//   · 默认【折叠】—— 每列每组只画「当前弹种名 + 当前备弹条 + 模式按钮(手动/自动/关闭)」。
//   · 鼠标【划过某一列】→ 该列【向上展开】为完整布局（组标题 / 大条(名字+数目+比例) /
//     模式按钮 / 小条行）；两列（0 防御 / 1 进攻）【独立】展开。展开后 = 旧的常显布局。
//   · setPosition 传的是组件【左下角】：底部锚定 ⇒ 展开时向上长，底边不动。
//
// 每组渲染（展开态）= 【头行：模块类型(组标题) + 当前弹种 + 数目/总数】+ 百分比行
//          + 1 大条 + 右侧 1 个【模式按钮】+ 1 行【并排】小条（其余项：名字在上、条在下，可点）。
// ★ 折叠态 = 【头行：模块类型 + 当前弹种】+ 大条 + 模式按钮（头行两态共用同一位置/尺寸）。
// 两列并排：组的 column 决定列（0 = 左，1 = 右）；每组占【固定高度】⇒ 两列底边对齐。
// 小条 hitbox 宽 = min(列宽 / 小条数, 列宽 × SMALL_MAX_W_RATIO)，条 = hitbox 的 7/8。
// 条填充 = 余量 / 容量。点小条 → 返回 (组, 项)；点模式按钮 → 返回 (组, ModeButton)。
// ============================================================
class AmmoSelectWidget {
public:
    struct Item {
        std::string name;    // 弹种名（显示用）
        std::string id;      // 调用方自用标识（组件不解释；导弹弹种 id 走这里）
        float ammo = 0.f;    // 当前余量
        float cap  = 0.f;    // 容量（上限）
        bool  dead = false;  // 该栏位【被打爆/失能】→ 它的备弹条改用红色低 alpha
    };
    struct Group {
        std::string title;         // 组标题（主炮 / 反舰弹 / 拦截弹 / CIWS）
        std::vector<Item> items;   // 全部候选项（CIWS = 逐门近防炮，无候选项的组可留空）
        int selected = -1;         // 选中项下标（= 大条）；越界/负数 → 取首项；分段组无意义
        int mode     = 1;          // 交战模式（0 手动 / 1 自动 / 2 关闭）；组件只按下标取标签与配色
        int column   = 0;          // 所在列（0 = 左，1 = 右）
        // ★ 分段组（CIWS）：大条【横切成 items.size() 段】各示一项（每段宽 = 条宽/段数，无空隙），
        //   文字取【合计】；不再画小条行（所有项都进了大条，且这些项不可点）。
        bool segmented = false;
    };
    // 点击结果：小条（选弹）或模式按钮（循环切模式）
    struct Pick {
        enum class Kind { Item, ModeButton };
        Kind kind  = Kind::Item;
        int  group = -1;
        int  item  = -1;      // 仅 Kind::Item 有效
    };

    void setData(std::vector<Group> groups);          // 数据入口（同时重算布局/高度）
    void setPosition(const sf::Vector2f& pos);        // 组件【左下角】（屏幕坐标；向上展开）
    void render(sf::RenderWindow& window);

    /// 返回被点击的小条 / 模式按钮；本次事件无点击 → nullopt（MouseMoved 用于刷新悬停高亮）。
    std::optional<Pick> handleEvent(const sf::Event& event,
                                    const sf::RenderWindow& window);

    float width()  const { return m_width; }
    float height() const { return m_height; }
    int   groupMode(int group) const;                 // 组当前模式（越界 → 1 自动）
    const Item* itemAt(int group, int item) const;    // 调用方取回 id 等

private:
    // 一条绘制行（大条 / 小条）
    struct Row {
        int   group = -1;
        int   item  = -1;
        int   slot  = -1;        // 可点击小条在 m_slots 的下标；-1 = 不可点
        bool  isBig   = false;
        bool  collapsed = false; // 大条：折叠态（只画头行 + 条，无数目/百分比/小条行）
        bool  segmented = false; // 大条：按【并排 N 段】画
        float nameY = 0.f;       // 头行顶（大条）/ 名字行顶（小条）
        float barY  = 0.f;       // 条 y
        float barH  = 0.f;       // 条高
        float barX  = 0.f;       // 条左缘（绝对，含列偏移）；大条 = 列左缘
        float barW  = 0.f;       // 条宽；大条 = 列宽 − 模式按钮占位
    };
    struct Slot { int group = -1, item = -1; sf::FloatRect rect; };
    struct ModeBtn { int group = -1; sf::FloatRect rect; };

    // ── 文字槽：一处文字一个 renderer（按数据数量动态生成，之后不销毁、不复用）──
    //   ★ 内容/字号/颜色没变 → 跳过 setText，保住已 shaping 的几何（否则每帧白重排）。
    //   ★ 槽数只在【装配期】确定（guns / ciws / magazines 战斗中不增删）⇒ 下标稳定。
    struct TextSlot {
        TextRender  r;
        std::string last;                       // 上次内容（相同则不动）
        unsigned    size  = 0;                  // 上次字号
        sf::Color   color = sf::Color::White;   // 上次颜色
    };
    static void growSlots(std::vector<TextSlot>& v, int n);   // 只增不减

    void layout();               // 依据数据算行位置（组件坐标：原点 = 左下角，y 向上为负）
    void drawBar(sf::RenderWindow& window, float ax, float ay, float w, float h,
                 float ratio, sf::Color fill, sf::Color backing);   // 坐标 =【屏幕绝对】
    // 写文字槽：有变化才落字；位置每帧按布局重设（只改 transform，不碰几何）
    void writeSlot(TextSlot& s, unsigned size, sf::Color color, const char* str,
                   float x, float cy, bool rightAlign);
    void writeSlotCentered(TextSlot& s, unsigned size, sf::Color color,
                           const char* str, float cx, float cy);
    int  slotAt(const sf::Vector2f& mouse) const;
    int  btnAt(const sf::Vector2f& mouse) const;
    int  colAt(const sf::Vector2f& mouse) const;   // 列号 0/1，列外 −1

    std::vector<Group>   m_groups;
    std::vector<Row>     m_rows;
    std::vector<Slot>    m_slots;
    std::vector<ModeBtn> m_btns;

    // ── 文字槽（下标一律 = 组 / 项，与数据同键）──
    std::vector<TextSlot>              m_titleText;   // [组] 头行的【模块类型】（组标题）
    std::vector<TextSlot>              m_bigName;     // [组] 大条名字行（左）
    std::vector<TextSlot>              m_bigNum;      // [组] 大条 "n/cap" 行（右）
    std::vector<TextSlot>              m_bigPct;      // [组] 大条 "%" 行（右）
    std::vector<TextSlot>              m_btnText;     // [组] 模式按钮文字
    std::vector<std::vector<TextSlot>> m_smallName;   // [组][项] 小条名字

    sf::Vector2f m_pos{0.f, 0.f};
    float m_width  = 0.f;
    float m_height = 0.f;
    int   m_hover    = -1;        // 悬停的小条（m_slots 下标）
    int   m_hoverBtn = -1;        // 悬停的模式按钮（m_btns 下标）
    // ★ 列展开态（0 = 防御/左，1 = 进攻/右）。是【交互状态】不是数据 ⇒ setData 里不重置。
    bool  m_colExpanded[2] = {false, false};

    // ★ 数值变化高亮：ammo 变化后 FLASH_SECONDS 内，该【条填充 + 封口 + 文字】一起改用强调色。
    sf::Clock m_clock;                                // 单调计时基准
    std::vector<std::vector<float>> m_flashUntil;     // [组][项] 高亮截止时刻（秒）

    sf::RectangleShape m_backing;
    sf::RectangleShape m_fill;
    sf::RectangleShape m_mark;   // 条两端堵头 / 当前位置封口（颜色跟随当前条色）
};
