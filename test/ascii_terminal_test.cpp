// ============================================================
// ascii_terminal_test.cpp — 倾斜发射架 HUD 组件（单行）
// ============================================================
// 结构：
//   TiltLauncherView   —— 单台渲染输入（纯数据），由外部系统填好后传进来
//   LauncherGroupView  —— 一组：组名 + 1~2 台（镜像对称的一对就是两行）
//   TiltLauncherRow    —— 行渲染器：只按传入的数据画
//   LauncherGroupPanel —— 组渲染器：上方组名，下方 1~2 行
//   DemoScene          —— 演示编组（正式接入时整段删掉）
//
// 一组的构成（数字都在条形前面，列位固定）：
//   AMX-9 // PAIR
//   L1 12[████████]20[████████████████]RELOAD
//   名字 架数 待发架 弹数 弹药/装填槽 状态词
//
// 垂发/水平弹药池（每行一个池）：
//   VLS 3  ████████████████████████████████░░░░░░░░
//   白 = 剩余，中 = 待发（仅水平），红 = 被摧毁，衬底 = 已打掉；
//   条长由满装量决定：<24 一格一发；≥24 起 24 格，之后每翻四倍 +2 格。
//   斜发不同：最多 8 个待发架、最多如实显示 16 发，超出按比例压缩。
//
// 渲染：每段一个常驻 TextSlot，内容没变就不重排，只更新变换。
//
// 独立程序：单独 target，只链 stg_core 复用 getSharedFont() / Palette。
// 运行要求：cwd = 构建目录（字体 assets/SarasaTermSC-Regular.ttf）。
// ============================================================
#include <SFML/Graphics.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <deque>
#include <optional>
#include <string>
#include <vector>

#include "Palette.h"  // 复用游戏配色（纸白 + 四档 alpha）
#include "Utility.h"  // 复用 getSharedFont()

// ============================================================
// PanelStyle — UI 元件的样式/布局参数（不是游戏数据）
// ============================================================
namespace PanelStyle {

inline constexpr sf::Vector2u WINDOW_SIZE{900u, 800u};
inline constexpr unsigned CHAR_SIZE = 24u;    // 字号；ASCII/方块 advance 都是 0.5em
inline constexpr float    LINE_PITCH = 36.f;  // 行距（组名 / 参数行 / 弹药行都用它）
inline constexpr float    ORIGIN_X = 60.f;    // 组件左边界
inline constexpr float    GROUP_A_Y = 80.f;   // 第一组（单台）
inline constexpr float    GROUP_B_Y = 190.f;  // 第二组（镜像双台）
inline constexpr float    POOLS_Y  = 330.f;   // 垂发弹药池段落
inline constexpr float    HORIZ_Y  = 520.f;   // 水平发射器弹药池段落
inline constexpr float    GUN_Y    = 620.f;   // 主炮段落

// 导弹条再压：高度 = 文字高度 × 这个比例（1.0 = 与中括号同高）
inline constexpr float MISSILE_BAR_HEIGHT_RATIO = 0.8f;

// 架数上限 8 格；斜发弹药条最多如实显示 16 发（超出按比例压缩）
inline constexpr int MAX_RACK_CELLS = 8;
inline constexpr int MAX_ROUND_CELLS = 16;

// ── 字符 ──
inline constexpr const char* GLYPH_FULL   = "█";  // U+2588 实心方块
inline constexpr const char* GLYPH_RACK   = "■";  // U+25A0 实心方块（待发架用，10×10px，文字高度）
inline constexpr const char* GLYPH_PART   = "□";  // U+25A1 空心方块（不足一格的余量）
inline constexpr const char* GLYPH_GHOST  = "░";  // U+2591 浅阴影（弹位空/装填衬底）
inline constexpr const char* GLYPH_RELOAD = "▒";  // U+2592 中阴影（装填中）

// ── 分栏列号（字符列）──
inline constexpr int COL_NAME     = 0;   // 名字
inline constexpr int COL_RACK_NUM = 3;   // 架数（2 位，右对齐）
inline constexpr int COL_RACK     = 5;   // 待发架方块串
inline constexpr int COL_AMMO_NUM = 16;  // 弹数（2 位，右对齐）
inline constexpr int COL_BAR      = 18;  // 弹药/装填槽
inline constexpr int COL_STATUS   = 37;  // 状态词：RELOAD / EMPTY

// ── 弹药条 ──
inline constexpr int MAX_AMMO_CELLS  = 56;  // 条长上限（垂发/水平/斜发共用同一条长公式）
inline constexpr int POOL_LABEL_CELLS = 6;  // 标签内容最多 6 格（3 全角 / 6 半角）
inline constexpr int POOL_LABEL_GAP   = 1;  // 标签与数字之间再留 1 格空隙
inline constexpr int COL_POOL_LABEL = 0;                                  // 池标签
inline constexpr int COL_POOL_NUM   = COL_POOL_LABEL + POOL_LABEL_CELLS + POOL_LABEL_GAP;  // 备弹数
inline constexpr int COL_POOL_BAR   = COL_POOL_NUM + 4;                   // 3 位数字 + 1 格空隙

// ── 主炮 ──
inline constexpr int GUN_BAR_CELLS = 24;  // 条长固定 24 格
// 每格画 2 根竖矩形，格内四等分：条 / 缝 / 条 / 缝，故宽 = 格宽 × 0.25
inline constexpr int   GUN_BAR_RECTS_PER_CELL = 2;
inline constexpr float GUN_BAR_RECT_WIDTH_RATIO = 0.25f;
inline constexpr float GUN_BAR_RECT_PITCH_RATIO = 0.5f;
inline constexpr int COL_GUN_LABEL = 0;   // 弹种名（6 格以内）
inline constexpr int COL_GUN_NUM   = 6;   // 读数 4 位（" 999" / " 99%"）
inline constexpr int COL_GUN_BAR   = COL_POOL_BAR;  // 与弹药池共用同一列，左括号对齐

}  // namespace PanelStyle

// ============================================================
// HudColor — 全局配色角色（所有元件共用，禁止各画各的）
// ============================================================
// 规则：文字按「标签 < 读数」两档；填充统一用标签档；空槽再暗一档；
//       红色分两档——告警文字用亮档，被摧毁的填充用标签档。
namespace HudColor {

inline sf::Color label() { return Palette::alpha(Palette::BLUE, Palette::A_LABEL); }  // 名字/标签/括号
inline sf::Color value() { return Palette::alpha(Palette::BLUE, Palette::A_EMPH);  }  // 读数/状态词/组名
inline sf::Color fill()  { return Palette::alpha(Palette::BLUE, Palette::A_LABEL); }  // 条形填充
inline sf::Color ghost() { return Palette::alpha(Palette::BLUE, Palette::A_TRACE); }  // 空槽衬底
inline sf::Color alarm() { return Palette::alpha(Palette::RED,  Palette::A_EMPH);  }  // 告警文字（EMPTY）
inline sf::Color lost()  { return Palette::alpha(Palette::RED,  Palette::A_LABEL); }  // 被摧毁的填充
inline sf::Color surface() { return Palette::alpha(Palette::BLUE, Palette::A_SURFACE); }  // 压暗档（非选中）

}  // namespace HudColor

// ============================================================
// TiltLauncherView — 渲染输入
// ============================================================
// ★ 这个结构是 UI 与逻辑的唯一接口：谁渲染谁只读它，谁模拟谁负责填它。
struct TiltLauncherView {
    enum class State { Firing, Reloading, Empty };

    std::string name      = "L1";             // 显示名
    int         racks     = 6;                // 剩余弹药架（含当前使用中的）
    int         rackTotal = 6;                // 总架数
    int         rounds    = 16;               // 当前架余弹
    int         capacity  = 16;               // 每架备弹上限
    State       state     = State::Firing;    // 工作状态
    float       reload01  = 0.f;              // 装填进度 0..1，仅 Reloading 有效
};

// ============================================================
// LauncherGroupView — 一组发射架
// ============================================================
// 单独一台 = 1 行；镜像对称的一对 = 2 行。组名显示在这一组的上方。
struct LauncherGroupView {
    std::string                   name;       // 组名
    std::vector<TiltLauncherView> launchers;  // 1 或 2 行
};

// ============================================================
// MissilePoolView — 垂发弹药聚合池（渲染输入）
// ============================================================
// 把全部垂发坑位按「满装量 / 剩余 / 被摧毁」聚合后交给 UI；
// 条长由满装量决定（见 ammoBarLength），不随开火变化。
struct MissilePoolView {
    std::string label;          // 显示名
    int capacity  = 0;          // 满装量 C（全部坑位满装之和）
    int rounds    = 0;          // 剩余可用
    int destroyed = 0;          // 随模块被摧毁而损失的
    int queued    = 0;          // 其中已下令、等待发射的（水平发射器用，垂发恒 0）
};

// ============================================================
// GunSlotView — 主炮的一个弹种槽（渲染输入）
// ============================================================
struct GunSlotView {
    std::string label;         // 弹种名
    int  rounds   = 0;         // 剩余
    int  capacity = 0;         // 满装
    bool selected = false;     // 当前选中弹种；非选中整体压暗一档
};

// ============================================================
// ChangeFlash — 数值变化后短暂提亮（0.2s 满 alpha）
// ============================================================
// 只做视觉提示：某个数字变了，它的条和括号在 0.2 秒内用最亮的一档画。
class ChangeFlash {
public:
    void update(float dt, int value) {
        if (!m_initialized) {          // 首帧只记录，不闪
            m_initialized = true;
            m_last = value;
            return;
        }
        if (value != m_last) {
            m_last = value;
            m_timer = kHoldSeconds;
        } else if (m_timer > 0.f) {
            m_timer = std::max(0.f, m_timer - dt);
        }
    }
    bool active() const { return m_timer > 0.f; }

private:
    static constexpr float kHoldSeconds = 0.5f;
    int   m_last = 0;
    float m_timer = 0.f;
    bool  m_initialized = false;
};

namespace {

// 把 value/total 映射到 width 格：总量不超过 width 时一格一个如实显示；
// 超过时按「value/total × width」上取整，保证"还有余量"不会显示成 0 格。
int cellsFor(int value, int total, int width) {
    if (total <= width)
        return std::clamp(value, 0, width);
    const int v = std::clamp(value, 0, total);
    return (v * width + total - 1) / total;
}

// 垂发弹药条长度：<32 发一格一发；≥32 发起从 32 格，每翻一倍 +4 格，封顶 56。
int ammoBarLength(int capacity) {
    if (capacity < 24)
        return std::max(0, capacity);
    int quadruplings = 0;
    for (long long base = 24; base * 4 <= capacity; base *= 4)
        ++quadruplings;
    return std::min(24 + 2 * quadruplings, PanelStyle::MAX_AMMO_CELLS);
}

// ceil(value × length / units)：有量就不显示成 0 格。
int scaledCells(int value, int units, int length) {
    if (units <= 0 || length <= 0 || value <= 0)
        return 0;
    const long long num = static_cast<long long>(value) * length;
    return static_cast<int>((num + units - 1) / units);
}

// UTF-8 字符（可能多字节）重复 count 次；不要用 std::string(n, ch)。
std::string repeat(const char* glyph, int count) {
    std::string s;
    if (count > 0) {
        const std::size_t n = std::strlen(glyph);
        s.reserve(n * static_cast<std::size_t>(count));
        for (int i = 0; i < count; ++i)
            s += glyph;
    }
    return s;
}

// UTF-8 串占几个字符格（按码点数，不分配）。
std::size_t utf8Cells(const std::string& s) {
    std::size_t n = 0;
    for (unsigned char ch : s)
        if ((ch & 0xC0u) != 0x80u) ++n;
    return n;
}

}  // namespace

// ============================================================
// TextSlot — 一个常驻的文本格位
// ============================================================
// setString 会重建整段字的顶点（真正的开销），setPosition/setScale 只是变换。
// 所以每段文字固定一个 TextSlot：字符串/颜色没变就跳过重排。
class TextSlot {
public:
    TextSlot(const sf::Font& font, unsigned size) : m_text(font, "", size) {}

    // 返回这一段之后的左边界 x
    float draw(sf::RenderTarget& target, const std::string& utf8, float x, float y,
               sf::Color color, float cellW, float scaleY, float dy) {
        if (utf8.empty())
            return x;

        if (utf8 != m_shown) {
            m_text.setString(sf::String::fromUtf8(utf8.begin(), utf8.end()));
            m_shown = utf8;
        }
        if (!m_colorSet || color != m_color) {
            m_text.setFillColor(color);
            m_color = color;
            m_colorSet = true;
        }
        m_text.setScale({1.f, scaleY});
        m_text.setPosition({x, y + dy});
        target.draw(m_text);
        return x + cellW * static_cast<float>(utf8Cells(utf8));
    }

private:
    sf::Text    m_text;
    std::string m_shown;                   // 已提交的字符串（脏检查用）
    sf::Color   m_color{0, 0, 0, 0};
    bool        m_colorSet = false;
};

// ============================================================
// TiltLauncherRow — 一行倾斜发射架 HUD
// ============================================================
// 只做渲染：接收 TiltLauncherView 与左上角坐标，画出
//   架数  待发架方块串  弹数  弹药/装填槽  状态词
// 数字都在各自条形的前面，因此每一段的列位都是固定的。
class TiltLauncherRow {
public:
    explicit TiltLauncherRow(const sf::Font& font);

    void update(float dt, const TiltLauncherView& v);
    void draw(sf::RenderTarget& target, const TiltLauncherView& v, sf::Vector2f origin);

private:
    // 每行的固定段位（序号稳定，构造后不再增删）
    enum Slot {
        S_NAME, S_RACK_NUM, S_RACK_OPEN, S_RACK, S_RACK_PART, S_RACK_CLOSE,
        S_AMMO_NUM, S_BAR_OPEN, S_BAR_FILL, S_BAR_GHOST, S_BAR_CLOSE, S_STATUS,
        S_COUNT
    };

    float drawSlot(sf::RenderTarget& target, int slot, const std::string& utf8,
                   float x, float y, sf::Color color, bool block = false);

    float colX(float originX, int col) const { return originX + static_cast<float>(col) * m_cellW; }

    void drawAmmoBar(sf::RenderTarget& target, float x, float y,
                     const TiltLauncherView& v, bool hot);

    std::deque<TextSlot> m_slots;      // 每个逻辑段一个常驻 Text
    std::array<std::string, PanelStyle::MAX_RACK_CELLS + 1>  m_rackRun;
    std::array<std::string, PanelStyle::MAX_AMMO_CELLS + 1> m_fullRun;
    std::array<std::string, PanelStyle::MAX_AMMO_CELLS + 1> m_ghostRun;
    std::array<std::string, PanelStyle::MAX_AMMO_CELLS + 1> m_reloadRun;

    float m_cellW = 0.f;
    float m_blockScale = 1.f;  // 方块字形竖向压缩比（= 中括号高 / 方块高）
    float m_blockDY    = 0.f;  // 压缩后要下移的量，让方块顶对齐中括号顶
    ChangeFlash m_rackFlash;   // 架数变化 → 待发架提亮
    ChangeFlash m_ammoFlash;   // 余弹变化 → 弹药条提亮
};

TiltLauncherRow::TiltLauncherRow(const sf::Font& font)
    : m_cellW(font.getGlyph(U'0', PanelStyle::CHAR_SIZE, false).advance) {
    // 方块 █ 的墨迹是满格 1.25em（30px@24），中括号只有 23.18px；
    // 竖向压缩到中括号高度，行内就不会顶满、和文字同高。
    // 缩放以落点为原点，而方块墨迹顶正好落在落点上（hhea ascent = 965 = 方块顶），
    // 所以只需下移“两个墨迹顶的差”。
    const sf::Glyph& block   = font.getGlyph(U'\u2588', PanelStyle::CHAR_SIZE, false);
    const sf::Glyph& bracket = font.getGlyph(U'[', PanelStyle::CHAR_SIZE, false);
    // 先压到中括号高度，再按比例继续压（竖直居中，不贴顶）
    m_blockScale = bracket.bounds.size.y / block.bounds.size.y
                 * PanelStyle::MISSILE_BAR_HEIGHT_RATIO;
    m_blockDY    = bracket.bounds.position.y - block.bounds.position.y
                 + bracket.bounds.size.y * (1.f - PanelStyle::MISSILE_BAR_HEIGHT_RATIO) * 0.5f;

    for (int i = 0; i < S_COUNT; ++i)
        m_slots.emplace_back(font, PanelStyle::CHAR_SIZE);

    // 连续重复串预生成：避免每帧拼长字符串
    for (int i = 0; i <= PanelStyle::MAX_RACK_CELLS; ++i)
        m_rackRun[static_cast<std::size_t>(i)] = repeat(PanelStyle::GLYPH_RACK, i);
    for (int i = 0; i <= PanelStyle::MAX_AMMO_CELLS; ++i) {
        m_fullRun[static_cast<std::size_t>(i)]   = repeat(PanelStyle::GLYPH_FULL, i);
        m_ghostRun[static_cast<std::size_t>(i)]  = repeat(PanelStyle::GLYPH_GHOST, i);
        m_reloadRun[static_cast<std::size_t>(i)] = repeat(PanelStyle::GLYPH_RELOAD, i);
    }
}

void TiltLauncherRow::update(float dt, const TiltLauncherView& v) {
    m_rackFlash.update(dt, v.racks);
    m_ammoFlash.update(dt, v.rounds);
}

void TiltLauncherRow::draw(sf::RenderTarget& target, const TiltLauncherView& v,
                           sf::Vector2f origin) {
    const sf::Color bright = HudColor::value();   // 读数
    const sf::Color mid    = HudColor::label();   // 名字/括号
    const sf::Color fill   = HudColor::fill();    // 条形填充
    const sf::Color danger = HudColor::alarm();   // EMPTY

    // 数字刚变过 → 这条的填充和括号提到满 alpha
    const sf::Color rackFrame = m_rackFlash.active() ? bright : mid;
    const sf::Color rackFill  = m_rackFlash.active() ? bright : fill;

    const float y = origin.y;
    char        text[24];

    drawSlot(target, S_NAME, v.name, colX(origin.x, PanelStyle::COL_NAME), y, mid);

    // ── 架数 + 待发架 ──
    std::snprintf(text, sizeof(text), "%2d", v.racks);
    drawSlot(target, S_RACK_NUM, text, colX(origin.x, PanelStyle::COL_RACK_NUM), y, bright);

    const int rackCells = std::min(v.rackTotal, PanelStyle::MAX_RACK_CELLS);
    // 架位压缩：能整除就只是整格；不足一格的部分用一格空心块表示
    int  rackFilled  = rackCells;
    bool rackPartial = false;
    if (v.rackTotal <= rackCells) {
        rackFilled = std::clamp(v.racks, 0, rackCells);          // 不压缩：一格一架
    } else if (v.rackTotal > 0) {
        const float exact = static_cast<float>(v.racks) * static_cast<float>(rackCells)
                          / static_cast<float>(v.rackTotal);
        rackFilled  = std::clamp(static_cast<int>(std::floor(exact)), 0, rackCells);
        rackPartial = (exact - static_cast<float>(rackFilled) > 1e-4f) &&
                      (rackFilled < rackCells);
    }

    float x = colX(origin.x, PanelStyle::COL_RACK);
    x = drawSlot(target, S_RACK_OPEN, "[", x, y, rackFrame);
    x = drawSlot(target, S_RACK, m_rackRun[static_cast<std::size_t>(rackFilled)],
                 x, y, rackFill, false);   // ■ 本身是文字高度，不再竖向压缩
    if (rackPartial)
        x = drawSlot(target, S_RACK_PART, PanelStyle::GLYPH_PART, x, y, rackFill, false);
    x += m_cellW * static_cast<float>(rackCells - rackFilled - (rackPartial ? 1 : 0));
    drawSlot(target, S_RACK_CLOSE, "]", x, y, rackFrame);

    // ── 弹数 + 弹药/装填槽 ──
    if (v.capacity > 99) {
        const int pct = static_cast<int>(
            std::ceil(100.0 * static_cast<double>(v.rounds) / static_cast<double>(v.capacity)));
        std::snprintf(text, sizeof(text), "%2d%%", pct);
    } else {
        std::snprintf(text, sizeof(text), "%2d", v.rounds);
    }
    drawSlot(target, S_AMMO_NUM, text, colX(origin.x, PanelStyle::COL_AMMO_NUM), y, bright);

    drawAmmoBar(target, colX(origin.x, PanelStyle::COL_BAR), y, v, m_ammoFlash.active());

    // ── 状态词（只两种，都大写）──
    if (v.state == TiltLauncherView::State::Reloading)
        drawSlot(target, S_STATUS, "RELOAD", colX(origin.x, PanelStyle::COL_STATUS), y, bright);
    else if (v.state == TiltLauncherView::State::Empty)
        drawSlot(target, S_STATUS, "EMPTY", colX(origin.x, PanelStyle::COL_STATUS), y, danger);
}

// 弹药 / 装填共用同一组槽位：装填时用浅网点平推，发射时按发数点亮
void TiltLauncherRow::drawAmmoBar(sf::RenderTarget& target, float x, float y,
                                  const TiltLauncherView& v, bool hot) {
    const sf::Color fill = hot ? HudColor::value() : HudColor::fill();
    const sf::Color dim  = HudColor::ghost();
    const sf::Color mid  = hot ? HudColor::value() : HudColor::label();

    // 斜发弹药条：最多 16 格如实显示；弹药池（垂发/水平）另有 24 起的条长公式
    const int cells = std::min(v.capacity, PanelStyle::MAX_ROUND_CELLS);

    int         filled = 0;
    const std::string* run = &m_fullRun[0];

    if (v.state == TiltLauncherView::State::Reloading) {
        // 上取整：进度一进入下一格就点亮，装填末尾先看到"整条 ▒ 填满"，再切回实心 █
        filled = std::clamp(static_cast<int>(std::ceil(v.reload01 * static_cast<float>(cells))),
                            0, cells);
        run = &m_reloadRun[static_cast<std::size_t>(filled)];
    } else {
        filled = cellsFor(v.rounds, v.capacity, cells);
        run = &m_fullRun[static_cast<std::size_t>(filled)];
    }

    x = drawSlot(target, S_BAR_OPEN, "[", x, y, mid);
    x = drawSlot(target, S_BAR_FILL, *run, x, y, fill, true);
    x = drawSlot(target, S_BAR_GHOST, m_ghostRun[static_cast<std::size_t>(cells - filled)],
                 x, y, dim, true);
    drawSlot(target, S_BAR_CLOSE, "]", x, y, mid);
}

float TiltLauncherRow::drawSlot(sf::RenderTarget& target, int slot, const std::string& utf8,
                                float x, float y, sf::Color color, bool block) {
    TextSlot& s = m_slots[static_cast<std::size_t>(slot)];
    return s.draw(target, utf8, x, y, color, m_cellW,
                  block ? m_blockScale : 1.f, block ? m_blockDY : 0.f);
}

// ============================================================
// LauncherGroupPanel — 一组发射架：上方组名，下方 1~2 行参数
// ============================================================
// 一个 Panel 自带两行渲染器（各一套常驻 Text），组与组之间互不共用状态。
class LauncherGroupPanel {
public:
    explicit LauncherGroupPanel(const sf::Font& font)
        : m_name(font, PanelStyle::CHAR_SIZE)
        , m_cellW(font.getGlyph(U'0', PanelStyle::CHAR_SIZE, false).advance) {
        for (int i = 0; i < 2; ++i)
            m_rows.emplace_back(font);
    }

    void update(float dt, const LauncherGroupView& g) {
        const std::size_t rows = std::min<std::size_t>(g.launchers.size(), 2);
        for (std::size_t i = 0; i < rows; ++i)
            m_rows[i].update(dt, g.launchers[i]);
    }

    void draw(sf::RenderTarget& target, const LauncherGroupView& g, sf::Vector2f origin) {
        const sf::Color bright = HudColor::value();   // 组名与读数同档

        m_name.draw(target, g.name, origin.x, origin.y, bright, m_cellW, 1.f, 0.f);

        const std::size_t rows = std::min<std::size_t>(g.launchers.size(), 2);
        for (std::size_t i = 0; i < rows; ++i) {
            const float y = origin.y + (1.f + static_cast<float>(i)) * PanelStyle::LINE_PITCH;
            m_rows[i].draw(target, g.launchers[i], {origin.x, y});
        }
    }

private:
    TextSlot                    m_name;  // 组名
    std::deque<TiltLauncherRow> m_rows;  // 最多两行，各占一套常驻 Text
    float                       m_cellW = 0.f;
};

// ============================================================
// MissilePoolRow — 一行垂发弹药池
// ============================================================
// 白块 = 剩余可用，红块 = 被摧毁，衬底 = 已打掉（三段依次排列）。
class MissilePoolRow {
public:
    explicit MissilePoolRow(const sf::Font& font);

    void update(float dt, const MissilePoolView& v) { m_flash.update(dt, v.rounds); }
    void draw(sf::RenderTarget& target, const MissilePoolView& v, sf::Vector2f origin);

private:
    enum Slot { S_LABEL, S_NUM, S_BAR_OPEN, S_WHITE, S_QUEUED, S_GHOST, S_RED, S_BAR_CLOSE, S_COUNT };

    float drawSlot(sf::RenderTarget& target, int slot, const std::string& utf8,
                   float x, float y, sf::Color color, bool block = false);

    float colX(float originX, int col) const { return originX + static_cast<float>(col) * m_cellW; }

    std::deque<TextSlot> m_slots;
    std::array<std::string, PanelStyle::MAX_AMMO_CELLS + 1> m_block;
    std::array<std::string, PanelStyle::MAX_AMMO_CELLS + 1> m_mid;     // 待发（中等填充）
    std::array<std::string, PanelStyle::MAX_AMMO_CELLS + 1> m_shade;   // 空格 + 被摧毁共用低填充
    ChangeFlash m_flash;   // 剩余数变化 → 整条提亮

    float m_cellW = 0.f;
    float m_blockScale = 1.f;
    float m_blockDY    = 0.f;
};

MissilePoolRow::MissilePoolRow(const sf::Font& font)
    : m_cellW(font.getGlyph(U'0', PanelStyle::CHAR_SIZE, false).advance) {
    const sf::Glyph& block   = font.getGlyph(U'\u2588', PanelStyle::CHAR_SIZE, false);
    const sf::Glyph& bracket = font.getGlyph(U'[', PanelStyle::CHAR_SIZE, false);
    // 先压到中括号高度，再按比例继续压（竖直居中，不贴顶）
    m_blockScale = bracket.bounds.size.y / block.bounds.size.y
                 * PanelStyle::MISSILE_BAR_HEIGHT_RATIO;
    m_blockDY    = bracket.bounds.position.y - block.bounds.position.y
                 + bracket.bounds.size.y * (1.f - PanelStyle::MISSILE_BAR_HEIGHT_RATIO) * 0.5f;

    for (int i = 0; i < S_COUNT; ++i)
        m_slots.emplace_back(font, PanelStyle::CHAR_SIZE);

    for (int i = 0; i <= PanelStyle::MAX_AMMO_CELLS; ++i) {
        m_block[static_cast<std::size_t>(i)] = repeat(PanelStyle::GLYPH_FULL, i);
        m_mid[static_cast<std::size_t>(i)]   = repeat(PanelStyle::GLYPH_RELOAD, i);
        m_shade[static_cast<std::size_t>(i)] = repeat(PanelStyle::GLYPH_GHOST, i);
    }
}

void MissilePoolRow::draw(sf::RenderTarget& target, const MissilePoolView& v,
                          sf::Vector2f origin) {
    const sf::Color bright = HudColor::value();   // 读数
    const sf::Color mid    = HudColor::label();   // 标签/括号
    const sf::Color fill   = HudColor::fill();    // 可用弹药
    const sf::Color dim    = HudColor::ghost();   // 已打掉
    const sf::Color lost   = HudColor::lost();    // 被摧毁

    const float y = origin.y;
    drawSlot(target, S_LABEL, v.label, colX(origin.x, PanelStyle::COL_POOL_LABEL), y, mid);

    // 只统计可用弹药；上限 999，超过改用百分比（3 位右对齐，列位不动）
    char numText[16];
    if (v.rounds > 999 && v.capacity > 0) {
        int pct = static_cast<int>(std::ceil(100.0 * static_cast<double>(v.rounds) /
                                             static_cast<double>(v.capacity)));
        pct = std::min(pct, 99);   // 3 位放不下 100%，满装显示 99%
        std::snprintf(numText, sizeof(numText), "%2d%%", pct);
    } else {
        std::snprintf(numText, sizeof(numText), "%3d", v.rounds);
    }
    drawSlot(target, S_NUM, numText, colX(origin.x, PanelStyle::COL_POOL_NUM), y, bright);

    const int length = ammoBarLength(v.capacity);
    const int remain = scaledCells(v.rounds, v.capacity, length);
    const int queued = std::min(scaledCells(v.queued, v.capacity, length), remain);
    const int white  = remain - queued;
    const int red    = std::min(scaledCells(v.destroyed, v.capacity, length), length - remain);
    const int ghost  = length - remain - red;

    float x = colX(origin.x, PanelStyle::COL_POOL_BAR);
    const sf::Color frame = m_flash.active() ? HudColor::value() : mid;
    const sf::Color body  = m_flash.active() ? HudColor::value() : fill;
    x = drawSlot(target, S_BAR_OPEN, "[", x, y, frame);
    // 白（自由）= 实心；中（待发）= 中等填充；都是同一个 alpha，只有密度差
    x = drawSlot(target, S_WHITE, m_block[static_cast<std::size_t>(white)], x, y, body, true);
    x = drawSlot(target, S_QUEUED, m_mid[static_cast<std::size_t>(queued)], x, y, body, true);
    // 已打掉：低填充衬底；被摧毁：同样低填充，但红色、贴在最右端，和待发槽区分开
    x = drawSlot(target, S_GHOST, m_shade[static_cast<std::size_t>(ghost)], x, y, dim, true);
    x = drawSlot(target, S_RED, m_shade[static_cast<std::size_t>(red)], x, y, lost, true);
    drawSlot(target, S_BAR_CLOSE, "]", x, y, frame);
}

float MissilePoolRow::drawSlot(sf::RenderTarget& target, int slot, const std::string& utf8,
                               float x, float y, sf::Color color, bool block) {
    TextSlot& s = m_slots[static_cast<std::size_t>(slot)];
    return s.draw(target, utf8, x, y, color, m_cellW,
                  block ? m_blockScale : 1.f, block ? m_blockDY : 0.f);
}

// ============================================================
// GunSlotRow — 主炮的一行弹种槽
// ============================================================
// 24 格固定长条：[|| || ||     ] —— 每格两根竖矩形（SFML 矩形，不用字形），
// 只画整数格、余量舍去；空格留白不铺底纹。
class GunSlotRow {
public:
    explicit GunSlotRow(const sf::Font& font);

    void update(float dt, const GunSlotView& v) {
        m_flash.update(dt, v.rounds);
    }
    void draw(sf::RenderTarget& target, const GunSlotView& v, sf::Vector2f origin);

private:
    enum Slot { S_LABEL, S_NUM, S_BAR_OPEN, S_BAR_CLOSE, S_COUNT };

    float drawSlot(sf::RenderTarget& target, int slot, const std::string& utf8,
                   float x, float y, sf::Color color);
    void  fillCell(sf::RenderTarget& target, float x, float y, sf::Color color);

    float colX(float originX, int col) const { return originX + static_cast<float>(col) * m_cellW; }

    std::deque<TextSlot> m_slots;
    sf::RectangleShape   m_rect;   // 复用同一根矩形，改位置后逐根画
    float m_cellW     = 0.f;
    float m_rectW     = 0.f;
    float m_rectPitch = 0.f;       // 格内两根矩形的间距
    float m_rectH     = 0.f;       // 与导弹条同高
    float m_rectDY    = 0.f;       // 条顶相对文字落点的偏移（与中括号墨迹同中线）
    ChangeFlash m_flash;           // 余弹变化 → 条与括号提亮
};

GunSlotRow::GunSlotRow(const sf::Font& font)
    : m_cellW(font.getGlyph(U'0', PanelStyle::CHAR_SIZE, false).advance) {
    // 高度直接取中括号墨高，与垂发/水平弹药条同一基准
    const sf::Glyph& bracket = font.getGlyph(U'[', PanelStyle::CHAR_SIZE, false);
    m_rectW     = m_cellW * PanelStyle::GUN_BAR_RECT_WIDTH_RATIO;
    m_rectPitch = m_cellW * PanelStyle::GUN_BAR_RECT_PITCH_RATIO;
    m_rectH     = bracket.bounds.size.y * PanelStyle::MISSILE_BAR_HEIGHT_RATIO;

    // 矩形不是字形，不吃 Text 的基线偏移：Glyph::bounds 的 y 比实际墨迹顶高出一个
    // ascent，直接拿来用会让整条上浮。改用一次 [ 的全局包围盒量出真实墨迹顶。
    const std::string open = "[";
    sf::Text probe(font, sf::String::fromUtf8(open.begin(), open.end()),
                   PanelStyle::CHAR_SIZE);
    probe.setPosition({0.f, 0.f});
    m_rectDY = probe.getGlobalBounds().position.y
             + (bracket.bounds.size.y - m_rectH) * 0.5f;

    for (int i = 0; i < S_COUNT; ++i)
        m_slots.emplace_back(font, PanelStyle::CHAR_SIZE);
}

void GunSlotRow::draw(sf::RenderTarget& target, const GunSlotView& v, sf::Vector2f origin) {
    const bool sel = v.selected;

    // 选中：常态配色；非选中：整体降一档；数字刚变过 → 条与括号提到满 alpha
    const bool hot = m_flash.active();
    const sf::Color labelC = sel ? HudColor::label()   : HudColor::ghost();
    const sf::Color numC   = sel ? HudColor::value()   : HudColor::label();
    const sf::Color fillC  = hot ? HudColor::value()   : (sel ? HudColor::fill() : HudColor::ghost());
    const sf::Color emptyC = sel ? HudColor::ghost()   : HudColor::surface();
    const sf::Color frameC = hot ? HudColor::value()   : (sel ? HudColor::label() : HudColor::ghost());

    const float y = origin.y;
    drawSlot(target, S_LABEL, v.label, colX(origin.x, PanelStyle::COL_GUN_LABEL), y, labelC);

    // 读数：≥999 用百分比，否则数值；4 位定宽
    char num[8];
    if (v.rounds >= 999 && v.capacity > 0) {
        int pct = static_cast<int>(std::ceil(100.0 * static_cast<double>(v.rounds) /
                                             static_cast<double>(v.capacity)));
        pct = std::min(pct, 100);
        std::snprintf(num, sizeof(num), "%3d%%", pct);
    } else {
        std::snprintf(num, sizeof(num), "%4d", v.rounds);
    }
    drawSlot(target, S_NUM, num, colX(origin.x, PanelStyle::COL_GUN_NUM), y, numC);

    // 整数格填满，小数部分直接舍去（不画半填充）
    const int cells = PanelStyle::GUN_BAR_CELLS;
    int filled = cells;
    if (v.capacity > 0) {
        const double exact = static_cast<double>(v.rounds) * cells / static_cast<double>(v.capacity);
        filled = std::clamp(static_cast<int>(std::floor(exact)), 0, cells);
    }

    float x = colX(origin.x, PanelStyle::COL_GUN_BAR);
    x = drawSlot(target, S_BAR_OPEN, "[", x, y, frameC);
    for (int i = 0; i < filled; ++i)
        fillCell(target, x + static_cast<float>(i) * m_cellW, y, fillC);
    // 余下格位只推进 x，不铺底纹
    x += m_cellW * static_cast<float>(cells);
    drawSlot(target, S_BAR_CLOSE, "]", x, y, frameC);
}

float GunSlotRow::drawSlot(sf::RenderTarget& target, int slot, const std::string& utf8,
                           float x, float y, sf::Color color) {
    TextSlot& s = m_slots[static_cast<std::size_t>(slot)];
    return s.draw(target, utf8, x, y, color, m_cellW, 1.f, 0.f);
}

// 一格内画 GUN_BAR_RECTS_PER_CELL 根等宽竖矩形（等距，跨格也等距）
void GunSlotRow::fillCell(sf::RenderTarget& target, float x, float y, sf::Color color) {
    m_rect.setSize({m_rectW, m_rectH});
    m_rect.setFillColor(color);
    for (int i = 0; i < PanelStyle::GUN_BAR_RECTS_PER_CELL; ++i) {
        m_rect.setPosition({x + static_cast<float>(i) * m_rectPitch, y + m_rectDY});
        target.draw(m_rect);
    }
}

// ============================================================
// DemoLauncher — 演示驱动（正式接入时删掉这一段）
// ============================================================
// 只负责按时间推进 TiltLauncherView 里的数值；UI 不知道它的存在。
namespace Demo {
inline constexpr float FIRE_INTERVAL  = 0.22f;
inline constexpr float RELOAD_SECONDS = 2.0f;
inline constexpr float EMPTY_HOLD     = 2.5f;
}  // namespace Demo

class DemoLauncher {
public:
    DemoLauncher(const char* name, int rackTotal, int rounds, int capacity) {
        m_view.name      = name;
        m_view.racks     = rackTotal;
        m_view.rackTotal = rackTotal;
        m_view.rounds    = rounds;
        m_view.capacity  = capacity;
    }

    void update(float dt) {
        switch (m_view.state) {
        case TiltLauncherView::State::Firing: {
            m_fireTimer += dt;
            while (m_fireTimer >= Demo::FIRE_INTERVAL &&
                   m_view.state == TiltLauncherView::State::Firing) {
                m_fireTimer -= Demo::FIRE_INTERVAL;
                if (m_view.rounds > 0)
                    --m_view.rounds;
                if (m_view.rounds == 0) {
                    if (m_view.racks > 1) {
                        m_view.state = TiltLauncherView::State::Reloading;
                        m_view.reload01 = 0.f;
                    } else {
                        m_view.state = TiltLauncherView::State::Empty;
                        m_view.racks = 0;   // 最后一架也打空，余架归零，和 EMPTY 状态一致
                        m_emptyTimer = 0.f;
                    }
                }
            }
            break;
        }
        case TiltLauncherView::State::Reloading:
            m_view.reload01 += dt / Demo::RELOAD_SECONDS;
            if (m_view.reload01 >= 1.f) {
                m_view.reload01 = 1.f;
                --m_view.racks;
                m_view.rounds = m_view.capacity;
                m_fireTimer = 0.f;
                m_view.state = TiltLauncherView::State::Firing;
            }
            break;
        case TiltLauncherView::State::Empty:
            m_emptyTimer += dt;
            if (m_emptyTimer >= Demo::EMPTY_HOLD) {
                m_view.racks  = m_view.rackTotal;
                m_view.rounds = m_view.capacity;
                m_fireTimer = 0.f;
                m_view.state = TiltLauncherView::State::Firing;
            }
            break;
        }
    }

    const TiltLauncherView& view() const { return m_view; }

private:
    TiltLauncherView m_view;
    float m_fireTimer  = 0.f;
    float m_emptyTimer = 0.f;
};

// ============================================================
// DemoScene — 演示编组（正式接入时换成真实编组）
// ============================================================
// 一组单台 + 一组镜像双台，初始弹量错开，好一眼看到不同状态。
class DemoScene {
public:
    DemoScene()
        : m_single("L1", 4, 12, 12)
        , m_pairA("L1", 12, 20, 32)
        , m_pairB("L2", 12, 8, 32) {
        m_singleGroup.name = "SPRINT";
        m_singleGroup.launchers.resize(1);
        m_pairGroup.name = "Block-A";
        m_pairGroup.launchers.resize(2);
    }

    void update(float dt) {
        m_single.update(dt);
        m_pairA.update(dt);
        m_pairB.update(dt);
        m_singleGroup.launchers[0] = m_single.view();
        m_pairGroup.launchers[0]   = m_pairA.view();
        m_pairGroup.launchers[1]   = m_pairB.view();
    }

    const LauncherGroupView& singleGroup() const { return m_singleGroup; }
    const LauncherGroupView& pairGroup() const { return m_pairGroup; }
    const std::array<MissilePoolView, 4>& vlsPools() const { return m_vls; }
    const MissilePoolView& horizPool() const { return m_horiz; }
    const std::array<GunSlotView, 3>& gun() const { return m_gun; }

private:
    DemoLauncher      m_single;
    DemoLauncher      m_pairA;
    DemoLauncher      m_pairB;
    LauncherGroupView m_singleGroup;
    LauncherGroupView m_pairGroup;

    // 垂发：四种满装量，用来验证条长公式与红块比例
    std::array<MissilePoolView, 4> m_vls{{
        {"VLS 1", 20, 12, 2, 0},         // <32：一格一发，读数 12
        {"VLS 2", 64, 48, 4, 0},         // 36 格，读数 48
        {"VLS 3", 256, 200, 16, 0},      // 44 格，读数 200
        {"VLS 4", 2048, 1500, 40, 0},    // 56 格，读数 74%（超过 999）
    }};

    // 水平：混装聚合 + 待发段
    MissilePoolView m_horiz{"HORIZ", 200, 100, 0, 10};   // 100 剩里 10 发待发 → 18 白 + 2 中 + 20 衬底

    // 主炮：三种弹，只有当前选中的那个是常态亮度
    std::array<GunSlotView, 3> m_gun{{
        {"AP", 6400, 8000, true},    // ≥999 → 80%
        {"HE", 24, 60, false},       // <999 → 数值
        {"AA", 999, 1000, false},    // ≥999 → 100%
    }};
};

int main() {
    sf::RenderWindow window(sf::VideoMode(PanelStyle::WINDOW_SIZE),
                            "SpaceSTG // Launcher HUD",
                            sf::Style::Titlebar | sf::Style::Close);
    window.setVerticalSyncEnabled(true);

    LauncherGroupPanel singlePanel(getSharedFont());
    LauncherGroupPanel pairPanel(getSharedFont());
    DemoScene          scene;

    TextSlot vlsHeader(getSharedFont(), PanelStyle::CHAR_SIZE);
    TextSlot horizHeader(getSharedFont(), PanelStyle::CHAR_SIZE);
    TextSlot gunHeader(getSharedFont(), PanelStyle::CHAR_SIZE);
    std::deque<MissilePoolRow> vlsRows;
    for (std::size_t i = 0; i < scene.vlsPools().size(); ++i)
        vlsRows.emplace_back(getSharedFont());
    MissilePoolRow horizRow(getSharedFont());
    std::deque<GunSlotRow> gunRows;
    for (std::size_t i = 0; i < scene.gun().size(); ++i)
        gunRows.emplace_back(getSharedFont());

    sf::Clock clock;
    while (window.isOpen()) {
        while (const std::optional event = window.pollEvent()) {
            const bool closed = event->is<sf::Event::Closed>();
            const auto* key   = event->getIf<sf::Event::KeyPressed>();
            if (closed || (key != nullptr && key->code == sf::Keyboard::Key::Escape))
                window.close();
        }

        const float dt = clock.restart().asSeconds();
        scene.update(dt);

        // 变化提亮的计时器：每帧推进
        singlePanel.update(dt, scene.singleGroup());
        pairPanel.update(dt, scene.pairGroup());
        for (std::size_t i = 0; i < vlsRows.size(); ++i)
            vlsRows[i].update(dt, scene.vlsPools()[i]);
        horizRow.update(dt, scene.horizPool());
        for (std::size_t i = 0; i < gunRows.size(); ++i)
            gunRows[i].update(dt, scene.gun()[i]);

        window.clear(Palette::DARK_BASE);
        singlePanel.draw(window, scene.singleGroup(), {PanelStyle::ORIGIN_X, PanelStyle::GROUP_A_Y});
        pairPanel.draw(window, scene.pairGroup(), {PanelStyle::ORIGIN_X, PanelStyle::GROUP_B_Y});

        const sf::Color bright = HudColor::value();

        vlsHeader.draw(window, "垂发", PanelStyle::ORIGIN_X, PanelStyle::POOLS_Y,
                       bright, 0.f, 1.f, 0.f);
        for (std::size_t i = 0; i < vlsRows.size(); ++i) {
            const float y = PanelStyle::POOLS_Y + (1.f + static_cast<float>(i)) * PanelStyle::LINE_PITCH;
            vlsRows[i].draw(window, scene.vlsPools()[i], {PanelStyle::ORIGIN_X, y});
        }

        horizHeader.draw(window, "水平", PanelStyle::ORIGIN_X, PanelStyle::HORIZ_Y,
                         bright, 0.f, 1.f, 0.f);
        horizRow.draw(window, scene.horizPool(),
                      {PanelStyle::ORIGIN_X, PanelStyle::HORIZ_Y + PanelStyle::LINE_PITCH});

        gunHeader.draw(window, "主炮", PanelStyle::ORIGIN_X, PanelStyle::GUN_Y,
                       bright, 0.f, 1.f, 0.f);
        for (std::size_t i = 0; i < gunRows.size(); ++i) {
            const float y = PanelStyle::GUN_Y + (1.f + static_cast<float>(i)) * PanelStyle::LINE_PITCH;
            gunRows[i].draw(window, scene.gun()[i], {PanelStyle::ORIGIN_X, y});
        }

        window.display();
    }
    return 0;
}
