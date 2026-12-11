#pragma once
#include <SFML/Graphics.hpp>
#include <cstddef>
#include <deque>
#include <string>
#include <vector>
#include "../../contract/CommandQueue.h"
#include "../../contract/TelemetrySnapshot.h"
#include "../Widget.h"

namespace TerminalHudStyle {
inline constexpr unsigned CHAR_SIZE = 24;           // 与测试原型一致
inline constexpr float    LINE_PITCH = 36.f;
inline constexpr float    MARGIN_X   = 28.f;        // 面板左缘
inline constexpr float    BOTTOM_MARGIN = 28.f;     // 面板下缘距窗口下缘
inline constexpr float    MISSILE_BAR_HEIGHT_RATIO = 0.8f;

// ── 列位（字符格；原型 test/ascii_terminal_test.cpp 已分叉，不再逐格对应）──
inline constexpr int COL_NAME      = 0;
inline constexpr int COL_RACK_NUM  = 3;
inline constexpr int COL_RACK      = 6;   // 括号 + 4 方块 = 6 格（6..11）
inline constexpr int COL_AMMO_NUM  = 13;
inline constexpr int COL_BAR       = 17;  // 与弹数之间留 2 格：容得下 "100%" 四字符
inline constexpr int COL_STATUS    = 35;

inline constexpr int COL_POOL_LABEL = 0;
inline constexpr int COL_POOL_NUM   = 7;
inline constexpr int COL_POOL_BAR   = 11;

inline constexpr int COL_GUN_LABEL  = 0;
inline constexpr int COL_GUN_NUM    = 6;
inline constexpr int COL_GUN_BAR    = COL_POOL_BAR;

inline constexpr int MODE_COL_GLOBAL  = 10;  // 顶行三态按钮起始列
inline constexpr int MODE_COL_SECTION = 38;  // 主炮/近防段尾三态按钮起始列

// ── 字符格宽（hitbox / 按钮）──
inline constexpr int MODE_BTN_CELLS    = 6;  // [MAN] 这类按钮占的格数
inline constexpr int TOGGLE_BTN_CELLS  = 4;  // [ON] / [OFF]
inline constexpr int ROW_HIT_TAIL_CELLS = 2; // 行 hitbox 比内容多出的格数

// ── 弹药条 ──
inline constexpr int MAX_RAIL_ROUNDS = 16;   // 斜发一条最多如实显示的发数（超出按比例）
inline constexpr int GUN_BAR_CELLS   = 24;   // 火炮 ASCII 条格数

// 弹药池条：单位数阶梯（<24 一发一单位；≥24 起每翻四倍 +2，封顶 56 单位）
inline constexpr int POOL_BAR_UNIT_START = 24;
inline constexpr int MAX_POOL_BAR_UNITS  = 56;

// 导弹横条：每格两根竖条 → 同一满装量的物理长度减半（格数 = 发射单元数 / 2）
inline constexpr int MISSILE_BARS_PER_CELL = 2;
// 细竖条：单根宽 = 格宽 × 本比例；同格第二根偏移 = 格宽 × 本比例
inline constexpr float BAR_WIDTH_RATIO = 0.25f;
inline constexpr float BAR_HALF_RATIO  = 0.5f;

// 斜发弹药架方块：一排 4 个、最多两排（8 个）；超出按比例压缩、余量画空心
// 方块尺寸对齐旧版 ■ 字形（24px 字号下墨迹 10×10px，字符格 12px → 间距 2px）
inline constexpr int   RACK_SLOT_CELLS = 4;
inline constexpr int   MAX_RACK_SQUARES = 2 * RACK_SLOT_CELLS;
inline constexpr float RACK_SQUARE     = 10.f;
inline constexpr float RACK_GAP        = 2.f;
inline constexpr float RACK_PARTIAL_EPS = 1e-4f;   // 不足一整架的余量判据

inline constexpr int RACK_LABEL_LETTERS = 26;      // 行标 A..Z 循环
}  // namespace TerminalHudStyle

// 数值变化后短暂提亮（0.5s 满 alpha；首帧只记录，不闪）
class ChangeFlash {
public:
    void update(float dt, int value);
    bool active() const { return m_timer > 0.f; }

private:
    static constexpr float kHoldSeconds = 0.5f;
    int   m_last = 0;
    float m_timer = 0.f;
    bool  m_initialized = false;
};

// 需要竖向缩放的字形（█ 压成括号高）：TextRender 的 text 是 protected，只有派生类能调 setScale。
// ★ 文本池必须存本类型；**不要**把 TextRender 对象 static_cast 成 GlyphText（未定义行为）。
class GlyphText : public TextRender {
public:
    void drawScaled(sf::RenderWindow& w, float x, float y, float scaleY, float dy) {
        text.setScale({1.f, scaleY});
        text.setPosition({x, y + dy});
        TextRender::draw(w);
        text.setScale({1.f, 1.f});
    }
};

// ============================================================
// TerminalHud — 终端风格 HUD 面板（左下角锚定，向上生长）
// ============================================================
// 只做两件事：快照 → 绘制、点击 → CommandQueue。不持有任何玩法状态。
// 横条分工：
//   导弹（斜发/垂发/水平）— SFML 细竖条，每格两根，按根递减，无衬底
//   炮弹（主炮/近防）    — ASCII 方块条：█ 已装 + ░ 空槽
class TerminalHud {
public:
    TerminalHud();

    void update(float dt, const TelemetrySnapshot &snap); // 快照 → 版面（含 hitbox）
    void setAnchor(sf::Vector2f bottomLeft);              // 屏幕坐标：面板左下角
    void render(sf::RenderWindow &window);

    // true = 事件已被面板消费（点击命中）。按下与抬起都会消费命中，命令只在抬起沿发出
    bool handleEvent(const sf::Event &event, const sf::RenderWindow &window,
                     CommandQueue &out);

private:
    // 一段文字。scaleY != 1 时以文字落点为原点做竖向缩放（方块压缩）
    struct TextItem {
        std::string  text;
        sf::Vector2f pos;
        sf::Color    color;
        float        scaleY = 1.f;
        float        dy     = 0.f;
    };
    // 导弹横条：cells 格，每格 MISSILE_BARS_PER_CELL 根竖条
    struct BarItem {
        sf::FloatRect rect;
        int           cells  = 0;
        int           fillBars   = 0;   // 可用段（根）
        int           queuedBars = 0;   // 待发段（根，落在可用段尾部）
        int           lostBars   = 0;   // 被毁段（根，贴右端）
        sf::Color     cFill;
        sf::Color     cQueued;
        sf::Color     cLost;
    };
    // 斜发弹药架方块：hollow = 非整数余量（空心块）
    struct Square {
        sf::FloatRect rect;
        sf::Color     color;
        bool          hollow = false;
    };
    // 可点击区域。kind 决定载荷：
    //   WeaponMode  a = WeaponGroup, b = EngageMode
    //   RailToggle  a = 组下标, b = 当前是否开启（点一下取反）
    //   VlsPool / HorizPool  id = 弹种；a = 反舰候选, b = 拦截候选（命中即两个任务都点名）
    //   GunRow      a = 槽号
    struct Hit {
        enum class Kind { WeaponMode, RailToggle, VlsPool, HorizPool, GunRow };
        Kind          kind = Kind::WeaponMode;
        int           a = -1, b = -1;
        std::string   id;
        sf::FloatRect rect;
    };

    // 与快照表等长的"变化提亮"器：逐项推进（valueFn：表项 → 判变用的整数值）
    template <class Item, class ValueFn>
    void advanceFlashes(std::vector<ChangeFlash>& flashes, const std::vector<Item>& items,
                        float dt, ValueFn valueFn) {
        flashes.resize(items.size());
        for (std::size_t i = 0; i < items.size(); ++i)
            flashes[i].update(dt, valueFn(items[i]));
    }

    void build(const TelemetrySnapshot &snap);
    void clearLayout();
    void addText(std::string text, float x, float y, sf::Color color,
                 float scaleY = 1.f, float dy = 0.f);
    void addHit(Hit::Kind kind, int a, int b, float x, float y, float w, float h,
                const char *id = nullptr);
    sf::Vector2f screenOffset() const;

    // 导弹细竖条：只入队，render 时一次画完
    void addBar(float x, float y, int cells, int fillBars, int queuedBars, int lostBars,
                sf::Color fill, sf::Color queued, sf::Color lost);
    void appendMissileBar(const BarItem &bar, sf::Vector2f off);
    void addSquare(float x, float y, float size, sf::Color color, bool hollow);

    float m_y = 0.f;
    float rowTop() const { return m_y; }
    void  nextRow() { m_y += TerminalHudStyle::LINE_PITCH; }

    std::vector<TextItem>  m_texts;
    std::vector<BarItem>   m_bars;
    std::vector<Square>    m_squares;
    std::vector<Hit>       m_hits;
    std::deque<GlyphText>  m_slots;   // 文本池：下标与 m_texts 对应（内容相同时不重排字形）
    sf::VertexArray        m_barVerts{sf::PrimitiveType::Triangles};   // 全部竖条一帧一次 draw

    std::vector<ChangeFlash> m_railFlash;   // 按 snap.railLaunchers 下标
    std::vector<ChangeFlash> m_vlsFlash;    // 按 vlsPools 下标
    std::vector<ChangeFlash> m_horizFlash;  // 按 horizontalPools 下标
    std::vector<ChangeFlash> m_gunFlash;    // 按主炮槽下标

    sf::Vector2f m_anchor{0.f, 0.f};
    float        m_height = 0.f;
    float        m_cellW  = 0.f;
    float        m_blockScale = 1.f;  // █ 竖向压缩比（对齐中括号）
    float        m_blockDY    = 0.f;
    float        m_inkTop     = 0.f;  // 墨迹顶相对文字落点的偏移
    float        m_inkH       = 0.f;  // 中括号墨高
    float        m_barH       = 0.f;  // 条高 = 括号墨高 × 比例

    // 括号墨迹度量（架数槽要「刚好括上」方块）
    float        m_openInkLeft  = 0.f;
    float        m_openInkWidth = 0.f;
    float        m_closeInkLeft = 0.f;

    sf::RectangleShape m_rect;
};
