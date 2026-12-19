#pragma once
#include <SFML/Graphics.hpp>
#include <cstdint>
#include "CommonLayout.h"   // 跨页共用色（PLAYER_BLUE）
#include "../../core/Palette.h"   // 色值真源

// ============================================================
// DefaultLayout — 布局常量
// ============================================================
// 集中管理 HUD 中所有元素的屏幕坐标。
// ============================================================

namespace HUDLayout {

// ── 卡片外观（游戏内 HUD 与菜单页共用同一套）：近黑底 + 1px 描边 + 发丝线 ──
constexpr float SCREEN_MARGIN = 28.f;   // 卡片距屏幕边缘
constexpr float PANEL_PAD = 14.f;       // 卡片内边距
constexpr float PANEL_HEADER_H = 28.f;  // 卡片标题行高
constexpr float PANEL_GAP = 12.f;       // 卡片之间的间距
constexpr unsigned PANEL_TITLE_FONT = 15;
constexpr float PANEL_TITLE_TRACK = 1.35f;
inline const sf::Color PANEL_FILL(9, 10, 13, 96);   // HUD 与菜单面板共用底色
inline const sf::Color PANEL_LINE = Palette::alpha(Palette::WHITE, 52);
inline const sf::Color PANEL_RULE = Palette::alpha(Palette::WHITE, 28);

constexpr float HUD_WINDOW_PAD = 14.f;   // HudWindow 相对内容基区的外扩
constexpr float HUD_TITLE_H = 32.f;      // 标题栏高

// ── 左上角：合并栏位面板（反应堆 / 运动学）：栏位项【横排顶部】，内容在其下方纵向堆叠 ──
//   ★ 坐标为内容坐标（= 屏幕坐标 − 窗口拖动位移），与 HudWindow 内容渲染一致。
constexpr float LOGBAR_H = 6.f;          // 对数条高度（细条语言，与弹药条一致）
// 栏位项：横排在顶部（无底色，命中区只决定点击范围/文字左对齐）
constexpr float RKP_TAB_X = 26.f;         // 首个栏位项命中区左缘（文字左缘 = RKP_CONTENT_X）
constexpr float RKP_TAB_W = 180.f;         // 单个栏位项宽（贴合标签，不拖出右侧空区）
constexpr float RKP_TAB_H = 52.f;
constexpr float RKP_TAB_GAP_X = 36.f;
constexpr float RKP_TAB_GAP_Y = 24.f;     // 栏位行 → 内容 的纵向间距
// 内容【首行】额外下移（两个栏位【各自独立】；0 = 紧接栏位行下方）
constexpr float RKP_FIRST_DY_REACTOR = 0.f;   // 反应堆
constexpr float RKP_FIRST_DY_KINEM   = 41.4f;  // 运动学（原 24 + 半边长 17.4，整体下移）
constexpr float RKP_TAB_PAD_X = 16.f;     // 栏位项文字距命中区左缘（左对齐）
constexpr unsigned RKP_TAB_FONT = 30;
constexpr float RKP_TOP_Y = SCREEN_MARGIN + HUD_WINDOW_PAD + HUD_TITLE_H;   // 栏位行顶 y（= 内容基区顶）
// 内容列左缘 = 栏位项【文字】左缘（含内缩）⇒ 下方图表/滑条起点与"REACTOR"文字左侧对齐
constexpr float RKP_CONTENT_X = RKP_TAB_X + RKP_TAB_PAD_X;
// 无展开、无悬停预览时只显示栏位行：卡片宽收到第二个栏位项右缘
constexpr float RKP_TAB_ONLY_W =
    RKP_TAB_X + 2.f * RKP_TAB_W + RKP_TAB_GAP_X - RKP_CONTENT_X;
constexpr float RKP_MODE_DX = 548.f;   // 模式列相对内容左缘：460 图宽 + 88 间隙（右侧刻度也不碰）
constexpr float RKP_CHART_GAP = 18.f;
// 图后接【滑条行】的间隙（滑条标签浮在条上方）
constexpr float RKP_CHART_ROW_GAP = 60.f;
constexpr float RKP_SLIDER_BLOCK_H = 24.f;   // 反应堆栏位 T EQU 滑条块：条顶到内容下缘（含 8px 余量）
constexpr float RKP_NUM_ROW_H = 30.f;
constexpr float RKP_WIN_W = 768.f;      // 反应堆栏位内容宽（图表 + 右侧模式列 + 内边距）
constexpr float RKP_KIN_W = 500.f;      // 运动学栏位内容宽（滑条列 + 栏位行）
// 栏位项三态文字色：常态暗、悬浮亮、展开高亮
inline const sf::Color RKP_TAB_IDLE_TEXT  = Palette::alpha(Palette::WHITE, Palette::A_LABEL);
inline const sf::Color RKP_TAB_HOVER_TEXT = Palette::alpha(Palette::WHITE, Palette::A_EMPH);
inline const sf::Color RKP_TAB_ACTIVE_TEXT = Palette::WHITE;

constexpr float SLIDER_BAR_W = 500.f;   // 与运动学栏位内容等宽（整行铺满卡片）
constexpr float SLIDER_BAR_H = 6.f;

inline const sf::Color SLIDER_BACKING = Palette::alpha(Palette::WHITE, Palette::A_SURFACE); // 衬底
inline const sf::Color SLIDER_BAR     = Palette::alpha(Palette::WHITE, Palette::A_LABEL);   // 血条
inline const sf::Color SLIDER_VALUE            = Palette::alpha(Palette::WHITE, Palette::A_EMPH); // 当前值文本
inline const sf::Color SLIDER_LIMIT            = Palette::alpha(Palette::WHITE, Palette::A_TRACE); // 上下限文本
inline const sf::Color SLIDER_TICK_LINE        = Palette::alpha(Palette::WHITE, Palette::A_TRACE); // LogBar 刻度线
inline const sf::Color SLIDER_TICK_TEXT        = Palette::alpha(Palette::WHITE, Palette::A_TRACE); // LogBar 刻度标签
inline const sf::Color SLIDER_LABEL  = Palette::alpha(Palette::WHITE, Palette::A_LABEL); // 滑动条标签（小标）
inline const sf::Color LOGBAR_LABEL  = Palette::alpha(Palette::WHITE, Palette::A_LABEL); // 对数条标签（小标）


constexpr float HUD_SNAP_DISTANCE = 40.f;   // 拖动松手时距目标位置多近自动吸附
// 吸附目标的顶部留白 = 标题栏高度：默认外框顶边就在这个位置，拖动松手不会跳成贴顶
constexpr float HUD_SNAP_MARGIN_TOP = HUD_TITLE_H;
constexpr unsigned int HUD_TITLE_FONT = PANEL_TITLE_FONT;
constexpr float HUD_TITLE_TEXT_DX = 14.f;
constexpr float HUD_FOLD_SECONDS = 0.18f;
constexpr float HUD_ARROW_W = 16.f;
constexpr float HUD_ARROW_H = 16.f;
constexpr float HUD_ARROW_MARGIN = 10.f;
constexpr float HUD_LOCK_W = 16.f;
constexpr float HUD_LOCK_H = 16.f;
constexpr float HUD_LOCK_GAP = 10.f;
inline const sf::Color HUD_LOCK_ON     = Palette::alpha(Palette::WHITE, Palette::A_EMPH); // 锁定（白）
inline const sf::Color HUD_LOCK_OFF    = Palette::alpha(Palette::WHITE, Palette::A_LABEL); // 解锁（暗）
inline const sf::Color HUD_TITLE_TEXT  = Palette::alpha(Palette::WHITE, Palette::A_LABEL); // 标题文字
inline const sf::Color HUD_ARROW       = Palette::alpha(Palette::WHITE, Palette::A_TRACE); // 折叠箭头
// 信息窗背景：与菜单卡片同一套近黑底
inline const sf::Color HUD_BOX = PANEL_FILL;

inline const sf::Color TEXT_NORMAL = Palette::WHITE;

} // namespace HUDLayout

// ============================================================
// MinimapLayout — 右上角方形小地图
// ============================================================
namespace MinimapLayout {

constexpr float MAP_SCALE    = 1.75f;  // ★ 旋钮①：地图大小（1.0 = 基准 R=110）
constexpr float MARKER_SCALE = 1.0f;   // ★ 旋钮②：标记 / 速度线段（1.0 = 基准）

constexpr float R             = 110.f * MAP_SCALE;    // 方框半边长（像素）
constexpr float EDGE_PAD      =   8.f * MAP_SCALE;    // 贴边内缩，避免标记压住方框边
constexpr float CARD_TOP      = HUDLayout::SCREEN_MARGIN;                  // 与其他 HUD 卡片顶边对齐
constexpr float RIGHT_MARGIN  = HUDLayout::SCREEN_MARGIN;                 // 卡片右缘距窗口右缘
constexpr float CARD_PAD      = HUDLayout::PANEL_PAD;                     // 卡片内边距
constexpr float CARD_HEADER   = HUDLayout::PANEL_HEADER_H;                // 卡片标题行高（NAV + 模式）
constexpr float SHIP_DIA      =  11.f * MARKER_SCALE; // 舰船/自己/残骸 菱形对角线全长
constexpr float MISSILE_SIZE  =   9.f * MARKER_SCALE; // 导弹 三角边长（略小于菱形 → 一眼可辨）
constexpr float SEL_SCALE     =   2.f;                // 被锁定目标的标记放大倍数
constexpr float ZOOM_SCALE    =   2.f;                // 双击后小地图显示尺寸倍数
constexpr float DBLCLICK_S    =   0.2f;               // 双击判定时标（秒）
constexpr float AUTO_ZOOM_IN  =   1.05f;              // 自动量程：需变大时每帧乘
constexpr float AUTO_ZOOM_OUT =   0.95f;              // 自动量程：需变小时每帧乘
// 小地图点选命中半径（px）：只对在役敌舰生效
constexpr float PICK_R        =  26.f;
constexpr int   SCALE_MIN_CELLS = 3;      // 每轴总格数下限（3 = 中心 + 外框 + 一条内线）
constexpr int   SCALE_MAX_CELLS = 5;      // 每轴总格数上限
constexpr float RING_THICK       = 1.5f;   // 网格线宽（不跟旋钮，理由同方框边）
constexpr unsigned SCALE_TEXT_SIZE = 15;

// 量程 = 主视图可见半对角线 × 本系数。★ 这是【距离尺度】不是【尺寸】，两个旋钮都不影响它。
// 改这一个数就能整体调远近（5 = 视野半径的 5 倍，即面积的 25 倍）。
constexpr float MINIMAP_RANGE_FACTOR = 5.f;

// ── 相对速度线段（无箭头）──
constexpr float VEL_FULL_MPS = 1000.f;    // 到达满长所需的相对速度 (m/s)
constexpr float VEL_MAX_PX   = 40.f * MARKER_SCALE;   // 满长（跟标记尺寸）
constexpr float VEL_LINE_THICK = 1.6f;    // 线宽（两个旋钮都不跟）
constexpr float VEL_START_PX = 7.f * MARKER_SCALE;    // 线段起点距标记中心的距离
constexpr float VEL_DEADZONE_MPS = 2.f;

// ── 配色 ──
inline const sf::Color CRT_GREEN = Palette::CRT_GREEN;
inline sf::Color crtGreen(std::uint8_t a) {
    return Palette::alpha(Palette::CRT_GREEN, a);
}
inline const sf::Color BG(crtGreen(Palette::A_SURFACE));       // 方框内底色（低 alpha，不遮标记）
inline const sf::Color RING(crtGreen(Palette::A_TRACE));      // 比例尺网格线
inline const sf::Color RING_TEXT(crtGreen(Palette::A_EMPH));  // 比例尺数值文字
// 中心十字（水平/垂直基准线）：比网格再淡一点
constexpr float        CROSS_THICK = 1.5f;   // 线宽（不跟旋钮，理由同方框边）
inline const sf::Color CROSS(crtGreen(Palette::A_SURFACE));
inline const sf::Color SELF_COLOR    = Palette::alpha(Palette::PLAYER_BLUE, Palette::A_EMPH); // 自己
inline const sf::Color ENEMY_COLOR   = Palette::alpha(Palette::ENEMY_RED, Palette::A_EMPH);   // 敌舰
inline const sf::Color WRECK_COLOR   = Palette::alpha(Palette::WRECK, Palette::A_EMPH);       // 残骸
inline const sf::Color MISSILE_ENEMY = Palette::alpha(Palette::ENEMY_MISSILE, Palette::A_EMPH);// 敌导弹
inline const sf::Color MISSILE_ALLY  = Palette::alpha(Palette::ALLY_MISSILE, Palette::A_EMPH); // 我方导弹

} // namespace MinimapLayout

// ============================================================
// HitCameraLayout — 小地图左侧的命中观察摄像头
// ============================================================
namespace HitCameraLayout {

constexpr float FEED_W = 220.f;                 // 方形画面内容边长（像素）
constexpr float FEED_H = 220.f;
constexpr float CARD_W = FEED_W + HUDLayout::PANEL_PAD * 2.f;
constexpr float CARD_H = HUDLayout::PANEL_HEADER_H + HUDLayout::PANEL_PAD * 2.f + FEED_H;
constexpr float GAP_TO_MINIMAP = HUDLayout::PANEL_GAP;
constexpr float OSD_MARGIN = 9.f;               // 画面内读数/比例尺距边距离
constexpr float SCALE_BAR_TARGET_PX = 56.f;     // 比例尺期望宽度（最终吸附到 1/2/5 档）
constexpr unsigned OSD_FONT = 13;               // 画面内读数/比例尺字号

} // namespace HitCameraLayout

// ============================================================
// DualBarGaugeLayout — 底部：功率 / 加力 双横条仪表
// ============================================================
// 卡片 + 两行「标签 / 条 / 数值」；底边距窗口下缘 SCREEN_MARGIN。
namespace DualBarGaugeLayout {

constexpr float    CONTENT_W = 380.f;
constexpr float    CARD_W   = HUDLayout::PANEL_PAD * 2.f + CONTENT_W;
constexpr float    ROW_H    = 56.f;     // 行高：标题行（标签/数值）+ 全宽细条
constexpr float    CARD_H   = HUDLayout::PANEL_HEADER_H + ROW_H * 2.f + HUDLayout::PANEL_PAD;
constexpr float    BAR_H    = 8.f;
constexpr float    HEADER_DY = 16.f;    // 行顶 → 标签/数值行中心
constexpr float    BAR_DY    = 30.f;    // 行顶 → 条顶
constexpr unsigned TITLE_FONT = HUDLayout::PANEL_TITLE_FONT;
constexpr unsigned ROW_LABEL_FONT = 13;
constexpr unsigned ROW_VALUE_FONT = 24;
constexpr unsigned LIMIT_FONT = 12;
constexpr float    LABEL_TRACK = 1.35f;
constexpr float    LIMIT_DY = 10.f;     // 条底 → 上下限行中心

inline const sf::Color TRACK  = Palette::alpha(Palette::WHITE, Palette::A_SURFACE);
inline const sf::Color FILL   = Palette::alpha(Palette::WHITE, Palette::A_LABEL);
inline const sf::Color MARK   = Palette::alpha(Palette::WHITE, Palette::A_EMPH);   // 有变化时提亮
inline const sf::Color TEXT   = Palette::alpha(Palette::WHITE, Palette::A_EMPH);   // 数值
inline const sf::Color LABEL  = Palette::alpha(Palette::WHITE, Palette::A_LABEL);  // 标签
inline const sf::Color LIMIT  = Palette::alpha(Palette::WHITE, Palette::A_TRACE);  // 上下限

} // namespace DualBarGaugeLayout

// ============================================================
// ReadoutLayout — 底部组的遥测读数（与小地图已解耦）
// ============================================================
namespace ReadoutLayout {

constexpr int      ROW_COUNT = 8;      // ★ 行数（须与 LABELS 长度一致）
constexpr int      ROW_SELF  = 2;      // 前 2 行 = 本舰（无锁定目标时【只画这 2 行】）
constexpr float    ROW_H     = 28.f;   // 行高
constexpr float    TOP_GAP   = 8.f;    // 标题行下缘到首行的间距
constexpr unsigned FONT      = 18;
constexpr unsigned TITLE_FONT = HUDLayout::PANEL_TITLE_FONT;

// 行序：0-1 = 本舰（加速度 / 引擎功率）；2+ = 锁定目标的运动学（连线正交分解）
inline const char* const LABELS[ROW_COUNT] = {
    "ACCEL", "ENGINE", "DIST", "V-REL",
    "CLOSING", "LATERAL", "T-CPA", "D-CPA",
};

inline const sf::Color LABEL(MinimapLayout::crtGreen(Palette::A_LABEL));
inline const sf::Color VALUE(MinimapLayout::crtGreen(Palette::A_EMPH));
inline const sf::Color TARGET_LABEL(Palette::alpha(Palette::DANGER, Palette::A_LABEL));
inline const sf::Color TARGET_VALUE(Palette::alpha(Palette::DANGER, Palette::A_EMPH));

} // namespace ReadoutLayout

// ============================================================
// CrosshairReadoutLayout — 准心左下角的快捷武器读数
// ============================================================
namespace CrosshairReadoutLayout {

constexpr unsigned FONT   = 15;
constexpr float    LINE_H = 18.f;
constexpr float    DX     = -320.f;   // 鼠标左下：左缘 = 鼠标 x + DX
constexpr float    DY     =  18.f;    // 第一行顶 = 鼠标 y + DY
constexpr float    BAR_GAP = 10.f;    // 弹药名与备弹条之间的间距
constexpr float    BAR_W   = 132.f;   // 三条备弹条等宽
constexpr float    BAR_H   = 5.f;
constexpr float    AIM_GAP = 10.f;    // 主炮备弹条与 AIM 状态之间
inline const sf::Color COLOR(MinimapLayout::crtGreen(Palette::A_EMPH));
inline const sf::Color BAR_TRACK(MinimapLayout::crtGreen(Palette::A_TRACE));

} // namespace CrosshairReadoutLayout

// ============================================================
// DamagePreviewLayout — 右下角护甲/模块损伤示意图
// ============================================================
namespace DamagePreviewLayout {

constexpr float SCALE         = 0.75f;   // 整块损伤预览的尺寸倍率
constexpr float SHOW_SECONDS  = 4.f;     // 玩家受损后卡片显示时长
constexpr float FLASH_SECONDS = 2.f;     // 新受损甲片的红白闪烁时长
constexpr float FLASH_HALF_PERIOD_SECONDS = 0.125f;   // 红/白切换半周期

constexpr float PANEL         = 420.f * SCALE;   // 损伤图边长（正方形）
constexpr float RIGHT_MARGIN  = HUDLayout::SCREEN_MARGIN;
constexpr float BOTTOM_MARGIN = HUDLayout::SCREEN_MARGIN;
constexpr float CARD_PAD      = HUDLayout::PANEL_PAD * SCALE;
constexpr float CARD_HEADER   = HUDLayout::PANEL_HEADER_H * SCALE;
constexpr float COLLAPSED_H   = CARD_HEADER + CARD_PAD * 2.f;   // 平时仅标题框的高度
constexpr float LOCAL_FIT     = 1.05f;   // 视图跨度 = 本地包围盒对角线 × 本裕量

constexpr float    LIST_W   = 300.f * SCALE;  // 列表内容宽（卡片 = LIST_W + 2×CARD_PAD）
constexpr float    LIST_GAP = HUDLayout::PANEL_GAP * SCALE;   // 列表卡片右缘 ↔ 损伤图卡片左缘
constexpr float    LIST_CARD_W = LIST_W + 2.f * CARD_PAD;
constexpr float    ROW_H    = 28.f * SCALE;   // 行高
constexpr unsigned FONT     = static_cast<unsigned>(18.f * SCALE + 0.5f);
constexpr unsigned TITLE_FONT =
    static_cast<unsigned>(static_cast<float>(HUDLayout::PANEL_TITLE_FONT) * SCALE + 0.5f);

} // namespace DamagePreviewLayout
