#pragma once
#include <SFML/Graphics.hpp>
#include "core/Control.h"
#include "../contract/TelemetrySnapshot.h"
#include "Widget.h"   // TextRender
#include <string>
#include <vector>

// ============================================================
// WeaponSelectBox — 右下角武器选择框（点击哪一行就选中哪一行）
// ============================================================
// 需求⑤：把"按一下切下一个"换成"直接点选"。
// ★ 行内形态按手绘草图：左 = 弹种名，中 = 竖直余量条，右 = 三行数字
//   （总量 / 余量 / 百分比）。仍是纯文字 + 几何，无图标依赖 —— 将来有图标时
//   只需换"名称"那一列的绘制，命中判定与发命令的结构不用动。
//
// 两段：
//   主炮 —— 列【首门主炮】的各弹种槽。切换是全舰统一的（ShipEntity 对所有炮下同一
//           槽下标），故只列一门，与旧的单按钮同口径。
//   导弹 —— 列各弹种余量（对舰选型）。
//
// 与 UIControl 基类的关系：既要输入（点击 → push UICommand）又要显示（bind 遥测 → render），
// 与 ReactorTelegraphControl 同款 —— GameUI 持具体类型，故 bind 由 GameUI 直接调，
// 不走 Instrument 基类。
// ============================================================
class WeaponSelectBox : public UIControl {
public:
    WeaponSelectBox();

    /// 读遥测重建行表（行数变化时自动重排）
    void bind(const TelemetrySnapshot& snap);

    void layoutForWindow(const sf::RenderWindow& window) override;
    void handleEvent(const sf::Event& event, const sf::RenderWindow& window,
                     CommandQueue& cmdQueue) override;
    void render(sf::RenderWindow& window) override;

    /// 像素点是否落在框内 —— 供"点 UI 时不开火"判定用。
    /// （左键开火是轮询的，UI 事件不消费输入，故需外部显式询问；见 PlayingState::update）
    bool capturesPixel(const sf::Vector2i& pixel) const;

private:
    // ── 一行 ──
    // kind = Header 的行只是段标题：不可点、不参与命中、不画竖条与数字。
    struct Row {
        enum class Kind { Header, GunSlot, MissileType };
        Kind kind = Kind::Header;

        int gunSlot = -1;             // GunSlot 用：槽下标（= 遥测 slots 下标）
        const char* missileId = nullptr; // MissileType 用：弹种 id，指向注册表驻留字符串
        std::string label;            // 显示名（弹种名 / 段标题）

        float ammo     = 0.f;         // 竖直余量条与数字列的输入
        float capacity = 0.f;         // 0 → 不画填充（避免除零，见 render）

        bool selected = false;        // 当前选中
        bool enabled  = true;         // 无余量 / 已毁 → 变暗且不可点
        sf::FloatRect rect;           // 本帧命中矩形（relayout 填）
    };

    void relayout();   // 依行表与窗口尺寸重算框体与各行矩形
    /// 框内可见区（滚动裁剪 viewport + 命中二次判定共用同一份，避免两处各算一遍）
    sf::FloatRect innerRect() const;
    /// 画行内容（只在裁剪视图内调用）
    void drawRows(sf::RenderWindow& window, int hover);

    std::vector<Row> m_rows;
    sf::Vector2u m_winSize{0, 0};
    sf::FloatRect m_box;
    float m_contentH = 0.f;   // 全部行的总高（与框高比较决定是否出现滚动）
    float m_scroll   = 0.f;   // 当前滚动位移（0 = 顶端），relayout 里夹到合法范围
    sf::RectangleShape m_border;   // 外框（只描边）
    sf::RectangleShape m_rowBg;    // 复用：逐行画选中/悬停底色
    sf::RectangleShape m_bar;      // 复用：逐行画竖直余量条（先衬底、再填充）
    sf::RectangleShape m_iconBox;  // 复用：图标占位符（空框 + 中间短横）
    sf::RectangleShape m_scrollBar;// 滚动指示条（内容超出可见高时才画）
    TextRender m_text;             // 复用：逐行设文字
};
