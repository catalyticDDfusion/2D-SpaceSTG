#pragma once
#include <SFML/Graphics.hpp>
#include <deque>
#include <string>
#include <vector>
#include "../../contract/CommandQueue.h"
#include "../../contract/TelemetrySnapshot.h"
#include "../Widget.h"

namespace TerminalHudStyle {
inline constexpr unsigned CHAR_SIZE = 24;           // 与全局 HUD 字号一致
inline constexpr float    LINE_PITCH = 36.f;        // 行距
inline constexpr float    MARGIN_X   = 28.f;        // 面板左缘
inline constexpr float    BOTTOM_MARGIN = 28.f;     // 面板下缘距窗口下缘
inline constexpr float    BAR_HEIGHT_RATIO = 0.8f;  // 条高 = 中括号墨高 × 此比例
inline constexpr int      VALUE_COL   = 10;         // 数值列（右对齐到此列）
inline constexpr int      BAR_COL     = 20;         // 条左缘（格）
inline constexpr int      BAR_CELLS   = 24;         // 条长（格）
inline constexpr int      STATUS_COL  = BAR_COL + BAR_CELLS + 2;
inline constexpr int      MODE_COL    = 10;         // 全局模式按钮起始列
}  // namespace TerminalHudStyle

// ============================================================
// TerminalHud — 终端风格 HUD 面板（左下角锚定，向上生长）
// ============================================================
// 只做两件事：快照 → 绘制、点击 → CommandQueue。不持有任何玩法状态。
// 版式（自上而下）：
//   INTERCEPT [AUTO][MAN][OFF]        全局·拦截弹
//   ANTI-SHIP [AUTO][MAN][OFF]        全局·反舰弹
//   斜发 <组名>                [ON]   组尾开关（一组 = 一个对称对）
//     L1  12/32 [====    ] READY      每个发射架一行
//   垂发 / 水平                       池行（点行 = 选优先弹种）
//   主炮 ... [AUTO][MAN][OFF]         点行 = 选槽
//   近防 ... [AUTO][MAN][OFF]
class TerminalHud {
public:
    TerminalHud();

    void update(float dt, const TelemetrySnapshot &snap); // 快照 → 版面（含 hitbox）
    void setAnchor(sf::Vector2f bottomLeft);              // 屏幕坐标：面板左下角
    void render(sf::RenderWindow &window);

    // true = 事件已被面板消费（点击命中）
    bool handleEvent(const sf::Event &event, const sf::RenderWindow &window,
                     CommandQueue &out);

private:
    // ── 版面条目（update 内重建，render / handleEvent 只读）──
    struct TextItem {
        std::string  text;
        sf::Vector2f pos;              // 左上角（面板坐标）
        unsigned     size = 0;
        sf::Color    color;
        bool         rightAlign = false;  // 以 pos.x 为右缘
    };
    struct BarItem {
        sf::FloatRect rect;
        float fill   = 0.f;            // 0..1 可用段
        float queued = 0.f;            // 0..1 待发段（贴在可用段右端）
        float lost   = 0.f;            // 0..1 被毁段（贴右端）
        bool  dual   = false;          // 主炮：每格两根竖条
        sf::Color fillColor;
    };
    // 可点击区域。kind 决定载荷含义：
    //   WeaponMode  a = WeaponGroup, b = EngageMode
    //   RailToggle  a = 组下标, b = 当前是否开启（点一下取反）
    //   VlsPool / HorizPool  a = 池下标, id = 弹种
    //   GunRow      a = 槽号
    struct Hit {
        enum class Kind { WeaponMode, RailToggle, VlsPool, HorizPool, GunRow };
        Kind         kind = Kind::WeaponMode;
        int          a = -1, b = -1;
        std::string  id;
        sf::FloatRect rect;
        bool         enabled = true;
    };

    void build(const TelemetrySnapshot &snap);   // 版面全量重建
    void clearLayout();

    TextItem &addText(std::string text, float x, float y, unsigned size,
                      sf::Color color, bool rightAlign = false);
    void      addBar(float x, float y, float w, float h, float fill, float queued,
                     float lost, bool dual, sf::Color fillC);
    void      addHit(Hit::Kind kind, int a, int b, float x, float y, float w, float h,
                     bool enabled);
    sf::Vector2f screenOffset() const;   // 面板局部 → 屏幕（底对齐）

    void drawBar(sf::RenderWindow &window, const BarItem &bar, sf::Vector2f off);

    float m_y = 0.f;                    // 当前行顶（面板局部坐标，自上而下累加）
    float rowTop() const { return m_y; }
    void  nextRow() { m_y += TerminalHudStyle::LINE_PITCH; }

    std::vector<TextItem>  m_texts;
    std::vector<BarItem>   m_bars;
    std::vector<Hit>       m_hits;
    std::deque<TextRender> m_slots;     // 文本渲染器池（只增不减，下标与 m_texts 对应）

    sf::Vector2f m_anchor{0.f, 0.f};
    float        m_height = 0.f;        // 本轮版面总高（用于底对齐）
    float        m_cellW  = 0.f;        // 等宽字符宽
    float        m_barH   = 0.f;        // 条高（= 中括号墨高 × 0.8）
    float        m_inkTop = 0.f;        // 墨迹顶相对文字落点的偏移（Text 自带一个 ascent）
    float        m_inkH   = 0.f;        // 中括号墨高

    sf::RectangleShape m_rect;          // 复用矩形（条 / 双竖条）
};
