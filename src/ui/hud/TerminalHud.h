#pragma once
#include <SFML/Graphics.hpp>
#include <deque>
#include <string>
#include <vector>
#include "../../contract/CommandQueue.h"
#include "../../contract/TelemetrySnapshot.h"
#include "../Widget.h"

// ============================================================
// TerminalHudStyle — 左下 ARMAMENT 卡片的版式常量
// ============================================================
// 坐标为卡片内坐标（0,0 = 卡片左上角），列位固定，所有武器段共用。
// 面板几何用 HUDLayout 的卡片令牌（PANEL_PAD / PANEL_FILL / PANEL_LINE）。
namespace TerminalHudStyle {
inline constexpr float PANEL_W = 540.f;      // 卡片外宽 = CONTENT_W + 2×PANEL_PAD
inline constexpr float CONTENT_W = 512.f;
inline constexpr float ROW_H = 30.f;         // 武器行高
inline constexpr float SECTION_H = 26.f;     // 分组标题行高
inline constexpr float SECTION_GAP = 10.f;   // 分隔线与上下内容的间距
inline constexpr float CONTENT_TOP = 38.f;   // 标题行 28 + 10
inline constexpr float BAR_W = 150.f;
inline constexpr float BAR_H = 6.f;
inline constexpr float MODE_BTN_W = 44.f;
inline constexpr float MODE_BTN_H = 22.f;
inline constexpr float MODE_GROUP_GAP = 12.f;   // 模式切换与启停切换两个按钮之间的间距
inline constexpr float MODE_GROUP_W = 2.f * MODE_BTN_W + MODE_GROUP_GAP;
inline constexpr float AIM_BTN_W = 108.f;      // 主炮瞄准模式标签/按钮宽度
inline constexpr float AIM_BTN_GAP = 10.f;     // 瞄准模式按钮与 MAN/AUTO 控件之间的间距
inline constexpr float COMPACT_CONTENT_W = CONTENT_W - MODE_GROUP_W;  // 收起右侧按钮后的内容宽
inline constexpr float COMPACT_PANEL_W = PANEL_W - MODE_GROUP_W;      // 收起右侧按钮后的卡片宽
inline constexpr float COL_RACK_NUM_R = 68.f;   // 剩余架数（右对齐）
inline constexpr float COL_RACK_X = 80.f;       // 架数方块第一块左缘
inline constexpr float COL_COUNT_R = 236.f;     // 弹药数（右对齐）
inline constexpr float COL_BAR_X = 260.f;
inline constexpr float COL_STATUS_X = 424.f;
// 导弹池的两个任务标签（仅候选任务显示；位于弹药数量前，只显示选中态，点击入口是整行）
inline constexpr float COL_ROLE_ASM_X = 100.f;
inline constexpr float COL_ROLE_INT_X = 142.f;
inline constexpr float ROLE_CHIP_W = 38.f;
inline constexpr float ROLE_CHIP_H = 20.f;
inline constexpr unsigned ROLE_FONT = 12;
inline constexpr float ROLE_TRACK = 1.2f;
inline constexpr float RACK_SQUARE = 10.f;
inline constexpr float RACK_GAP = 2.f;
inline constexpr int   MAX_RACK_SQUARES = 8;
inline constexpr float RACK_PARTIAL_EPS = 1e-4f;
inline constexpr int   RACK_LABEL_LETTERS = 26;
inline constexpr unsigned ROW_FONT = 20;
inline constexpr unsigned SECTION_FONT = 13;
inline constexpr unsigned TITLE_FONT = 15;
inline constexpr unsigned BTN_FONT = 13;
inline constexpr float TEXT_TRACKING = 1.35f;   // 标题 / 分组小标 / 状态词的字距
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

// ============================================================
// TerminalHud — 左下 ARMAMENT 卡片（底对齐，向上生长）
// ============================================================
// 只做两件事：快照 → 版面、点击 → CommandQueue。不持有任何玩法状态。
// 所有数值条统一为横向细条：底轨 + 余量 + 待发 + 被毁；架数是方块（离散量）。
class TerminalHud {
public:
    TerminalHud();

    void update(float dt, const TelemetrySnapshot &snap); // 快照 → 版面（含 hitbox）
    void setAnchor(sf::Vector2f bottomLeft);              // 屏幕坐标：卡片左下角
    float panelHeight() const { return m_height; }        // 供 HUD 编排判断是否与左上卡片相撞
    bool isHovered() const { return m_hovered; }          // 鼠标正悬停在卡片上（控制区已展开）
    void updateHover(const sf::RenderWindow& window);      // 按当前卡片矩形刷新悬停/压缩态
    void render(sf::RenderWindow &window);

    // true = 事件已被面板消费（点击命中）。按下与抬起都会消费命中，命令只在抬起沿发出
    bool handleEvent(const sf::Event &event, const sf::RenderWindow &window,
                     CommandQueue &out);

private:
    // 一段文字。pos.x 按 align 解释为左缘 / 右缘 / 中心，pos.y 恒为行中心。
    struct TextItem {
        enum class Align { Left, Right, Center };
        std::string  text;
        sf::Vector2f pos;
        sf::Color    color;
        unsigned     size = TerminalHudStyle::ROW_FONT;
        float        tracking = 1.f;
        Align        align = Align::Left;
    };
    // 横向弹药条：三段比例都相对内容宽度，各自落在轨内（remain 从左，lost 贴右）
    struct BarItem {
        sf::FloatRect rect;
        float remain = 0.f, queued = 0.f, lost = 0.f;
        sf::Color cFill, cQueued, cLost;
    };
    // 架数方块：hollow = 非整数余量
    struct Square {
        sf::FloatRect rect;
        sf::Color     color;
        bool          hollow = false;
    };
    // 选中控件的白底（选中 = 白底黑字，未选中不画底 = 卡片黑底白字，无描边）
    struct Box {
        sf::FloatRect rect;
        sf::Color     fill;
    };
    // 可点击区域。kind 决定载荷：
    //   WeaponMode  a = WeaponGroup（点模式按钮：MAN ↔ AUTO）
    //   WeaponEnable a = WeaponGroup（点启停按钮：ON ↔ OFF）
    //   RailToggle  a = 组下标, b = 目标状态（1 = ON，0 = OFF）
    //   AmmoRow     id = 弹种，a/b = 该弹是否可反舰/可拦截
    //               整行：左键点名反舰，右键点名拦截；不可用的角色不点名但仍吃掉点击
    //   GunRow      a = 槽号
    //   AimMode     无载荷：主炮瞄准模式循环（手动 / 辅助 / 遥控）
    struct Hit {
        enum class Kind { WeaponMode, WeaponEnable, RailToggle, AmmoRow, GunRow, AimMode };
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
    void addText(std::string text, float x, float yCenter, sf::Color color,
                 unsigned size = TerminalHudStyle::ROW_FONT,
                 TextItem::Align align = TextItem::Align::Left, float tracking = 1.f);
    void addBar(float x, float yCenter, float remain, float queued, float lost,
                sf::Color fill, sf::Color queuedC, sf::Color lostC);
    void addHit(Hit::Kind kind, int a, int b, const sf::FloatRect &rect,
                const char *id = nullptr);
    sf::Vector2f screenOffset() const;

    float m_y = 0.f;                    // 下一行的顶 y（卡片内坐标）

    std::vector<TextItem>  m_texts;
    std::vector<BarItem>   m_bars;
    std::vector<Square>    m_squares;
    std::vector<Box>       m_boxes;
    std::vector<float>     m_rules;     // 分隔线的 y（卡片内坐标）
    std::vector<Hit>       m_hits;
    std::deque<TextRender> m_slots;     // 文本池：下标与 m_texts 对应（内容相同时不重排字形）
    sf::VertexArray        m_quads{sf::PrimitiveType::Triangles};   // 底轨/条/方块/控件底/分隔线一帧一次 draw

    std::vector<ChangeFlash> m_railFlash;   // 按 snap.railLaunchers 下标
    std::vector<ChangeFlash> m_vlsFlash;    // 按 vlsPools 下标
    std::vector<ChangeFlash> m_horizFlash;  // 按 horizontalPools 下标
    std::vector<ChangeFlash> m_gunFlash;    // 按主炮槽下标
    std::vector<ChangeFlash> m_ciwsFlash;   // 按 ciwsGuns 下标（只跟踪第一槽的弹数）

    // 最近一次非 OFF 的交战模式：OFF 时模式按钮仍显示它，重新 ON 时沿用它
    EngageMode m_modePref[kWeaponGroupCount] = {
        EngageMode::Auto, EngageMode::Auto, EngageMode::Auto, EngageMode::Auto };
    bool m_groupOn[kWeaponGroupCount] = { true, true, true, true };

    sf::Vector2f m_anchor{0.f, 0.f};
    float        m_height = 0.f;
    bool         m_hovered = false;       // 鼠标在卡片内才展开完整控制与全部弹药行
    TelemetrySnapshot m_lastSnap;          // 悬停切换时立即按当前快照重排
};
