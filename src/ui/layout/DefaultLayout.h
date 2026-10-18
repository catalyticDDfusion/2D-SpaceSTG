#pragma once
#include <SFML/Graphics.hpp>
#include <cstdint>
#include "CommonLayout.h"   // 跨页共用色（PLAYER_BLUE）
#include "../../core/Palette.h"   // 色值真源

// ============================================================
// DefaultLayout — 布局常量
// ============================================================
// 集中管理 HUD 中所有元素的屏幕坐标。
// 改布局只需编辑此文件，不碰逻辑代码。
// ============================================================

namespace HUDLayout {

// ── 信息窗（HudWindow）背景透明度 ──
// HUD 信息窗背景纯透明（0），只留文字/滑条/标题栏；
// 车钟扇弧透明度已拆开独立控制，见 TelegraphLayout::TELEGRAPH_ARC_ALPHA。
constexpr std::uint8_t HUD_WINDOW_ALPHA = 0;

// ── 左上角：合并栏位面板（反应堆 / 运动学）：栏位项【横排顶部】，内容在其下方纵向堆叠 ──
//   ★ 坐标为内容坐标（= 屏幕坐标 − 窗口拖动位移），与 HudWindow 内容渲染一致。
constexpr float LEFT_READOUT_DY = 120.f; // 行高（滑条+标签整体堆叠间距）
constexpr float LOGBAR_H = 20.f;        // 对数条高度（流率/功率/压强）
// 栏位项：横排在顶部（无底色，命中区只决定点击范围/文字左对齐）
constexpr float RKP_TAB_X = 56.f;         // 首个栏位项左缘
constexpr float RKP_TAB_W = 240.f;        // 栏位项命中区宽
constexpr float RKP_TAB_H = 52.f;         // 栏位项命中区高
constexpr float RKP_TAB_GAP_X = 36.f;     // 栏位项横向间距
constexpr float RKP_TAB_GAP_Y = 24.f;     // 栏位行 → 内容 的纵向间距
// 内容【首行】额外下移（两个栏位【各自独立】；0 = 紧接栏位行下方）
constexpr float RKP_FIRST_DY_REACTOR = 0.f;   // 反应堆
constexpr float RKP_FIRST_DY_KINEM   = 24.f;   // 运动学
constexpr float RKP_TAB_PAD_X = 16.f;     // 栏位项文字距命中区左缘（左对齐）
constexpr unsigned RKP_TAB_FONT = 30;     // 栏位项字号
constexpr float RKP_TOP_Y = 78.f;         // 栏位行顶 y（= 内容基区顶；上方留出标题栏）
// 内容列左缘 = 栏位项【文字】左缘（含内缩）⇒ 下方图表/滑条起点与"REACTOR"文字左侧对齐
constexpr float RKP_CONTENT_X = RKP_TAB_X + RKP_TAB_PAD_X;
constexpr float RKP_CHART_GAP = 18.f;   // 图与图之间的间隙
// 图后接【滑条行】的间隙（滑条标签浮在条上方）
constexpr float RKP_CHART_ROW_GAP = 60.f;
constexpr float RKP_NUM_ROW_H = 38.f;   // 纯数字行高
constexpr float RKP_NUM_LABEL_W = 120.f;// 数字行标签列宽（值自标签右缘起）
constexpr float RKP_WIN_W = 860.f;      // 窗口内容基区宽（图表 + 右侧刻度数字 + 余量）
// 栏位项三态文字色：常态暗、悬浮亮、展开高亮
inline const sf::Color RKP_TAB_IDLE_TEXT  = Palette::alpha(Palette::WHITE, Palette::A_LABEL);
inline const sf::Color RKP_TAB_HOVER_TEXT = Palette::alpha(Palette::WHITE, Palette::A_EMPH);
inline const sf::Color RKP_TAB_ACTIVE_TEXT = Palette::WHITE;

// ── 横向血条尺寸（左上合并栏位面板的滑条用）──
constexpr float SLIDER_BAR_W = 240.f;  // 血条宽
constexpr float SLIDER_BAR_H = 16.f;   // 血条高

// ── 竖版滑条组（功率 Z/X、加力 LShift/LCtrl）──
// ★ 位置由 BottomCenterLayout 算（屏幕下方居中组），本处只放尺寸。
constexpr float VSLIDER_BAR_W   = 26.f;   // 竖条宽
constexpr float VSLIDER_BAR_H   = 300.f;  // 竖条高
constexpr float VSLIDER_COL_GAP = 88.f;   // 相邻竖条的列间距（须容下左侧文字列）
constexpr float VSLIDER_BOTTOM_MARGIN = 40.f; // 竖条下缘距窗口下缘（也是整组底边）

// ── 滑条颜色（统一在此改配色；alpha 走四阶，见 Palette::A_*）──
inline const sf::Color SLIDER_BACKING = Palette::alpha(Palette::WHITE, Palette::A_SURFACE); // 衬底
inline const sf::Color SLIDER_BAR     = Palette::alpha(Palette::WHITE, Palette::A_LABEL);   // 血条
inline const sf::Color SLIDER_PENDING = Palette::WHITE; // 待发/目标条（接近不透明白）
inline const sf::Color SLIDER_VALUE            = Palette::alpha(Palette::WHITE, Palette::A_LABEL); // 当前值文本
inline const sf::Color SLIDER_LIMIT            = Palette::alpha(Palette::WHITE, Palette::A_TRACE); // 上下限文本
inline const sf::Color SLIDER_TICK_LINE        = Palette::alpha(Palette::WHITE, Palette::A_TRACE); // LogBar 刻度线
inline const sf::Color SLIDER_TICK_TEXT        = Palette::alpha(Palette::WHITE, Palette::A_TRACE); // LogBar 刻度标签
inline const sf::Color SLIDER_LABEL  = Palette::WHITE; // 滑动条标签（构造时赋值，不动态改）
inline const sf::Color LOGBAR_LABEL  = Palette::WHITE; // 对数条标签（构造时赋值，不动态改）

// ── 右上角：反应堆车钟（布局/手感常量见 layout/TelegraphLayout.h）──

// ── 可折叠信息窗（HudWindow）──
// 每个可拖拽信息框顶部有一条无装饰标题栏（仅标题文字 + 右侧斜切三角按钮），
// 点击三角平滑折叠/展开（折叠后只剩标题栏高度）。
constexpr float HUD_WINDOW_PAD = 14.f;
constexpr float HUD_SNAP_DISTANCE = 40.f;   // 拖动松手时距目标位置多近自动吸附
constexpr float HUD_TITLE_H = 32.f;
// 吸附目标的顶部留白 = 标题栏高度：默认外框顶边就在这个位置，拖动松手不会跳成贴顶
constexpr float HUD_SNAP_MARGIN_TOP = HUD_TITLE_H;
constexpr unsigned int HUD_TITLE_FONT = 17;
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
// 信息窗背景（alpha 由 HUD_WINDOW_ALPHA 统一控制，见本文件顶部）
inline const sf::Color HUD_BOX = Palette::alpha(Palette::GRAY, HUD_WINDOW_ALPHA);

// ── 菜单页按钮（主菜单/暂停共用）──
constexpr float MENU_BTN_W = 280.f; // 按钮宽
constexpr float MENU_BTN_H = 60.f;  // 按钮高
constexpr float MENU_BTN_DY = 75.f; // 按钮垂直间距
// 标题/按钮相对屏幕中心 (cx, cy) 的偏移
constexpr float MENU_TITLE_DY = -300.f; // 主菜单标题（上方）
constexpr float MENU_FIRST_DY = -90.f;  // 首个按钮

// ── 字体大小 ──
constexpr unsigned int FONT_SIZE_NORMAL = 24;
constexpr unsigned int FONT_SIZE_LARGE = 48;
constexpr unsigned int FONT_SIZE_TITLE = 64;

// ── FPS 显示（右下角锚定，位置由 layoutForWindow 计算）──

// ── 四角锚定边距（相对窗口边缘的像素偏移；UI 固定像素不随窗口缩放）──
// 设计参照 1600×1200，各角元素从边缘反推：右下角 = (1600-1400, 1200-1040) 等。
// layoutForWindow 用 winSize − 边距 得到实际锚定坐标，左上角元素保持绝对偏移。
constexpr float FPS_BOTTOM_MARGIN = 50.f; // FPS 距窗口右缘 / 下缘（右下角）

// ── 颜色 ──
inline const sf::Color TEXT_NORMAL = Palette::WHITE;
inline const sf::Color TEXT_DANGER = Palette::DANGER;
inline const sf::Color TEXT_OK     = Palette::OK;

} // namespace HUDLayout

// ============================================================
// MinimapLayout — 正下方（水平居中、贴下缘）的圆形小地图
// ============================================================
// ★ 形态：圆形、【正下方】、【我方恒在圆心】。
//   映射 = 以玩家为原点，径向【开根】而非线性：
//     t = |实体世界坐标 − 玩家世界坐标| / 量程   →   t' = sqrt(t)
//     屏幕偏移 = 单位方向 × (R − EDGE_PAD) × t'
//   量程 = 主视图【可见半对角线】× MINIMAP_RANGE_FACTOR，随滚轮缩放同步变化，
//   故"小地图 / 视野"的比例关系恒定（不会在拉远时被视野追上）。
//   ★ 为什么开根：线性会把近处目标全挤在圆心附近、远处堆在圆缘上，近场根本分不开；
//     开根后 1/4 量程落在【半半径】上，近场被显著拉开（代价是远场压缩，那正是我们要的）。
//   超出量程的实体**贴到圆缘**而不是消失 —— 保留"威胁在哪个方位"这个信息。
//
// ★ 符号【对齐 aimBox】：主视图与小地图用同一套符号，便于一眼对应 ——
//     舰船 / 自己 / 残骸 = 菱形（红 / 蓝 / 白，同 enemyAimBox / playerBox / debrisBox）
//     导弹               = 三角（敌方黄 / 我方绿，同 enemyMissileAimBox / playerMissileBox）
//     相对速度           = 无箭头线段（**与所属标记同色**）
//   小地图空间有限 ⇒ 一律【实心】，不画空心轮廓（那需要线宽，更吃空间）。
// ★ 不画：炮弹（数量最大且无信息量）、舰船朝向三角。（比例尺已改为同心环，见下方常量）
namespace MinimapLayout {

// ────────────────────────────────────────────────────────────
// ★★ 两个【独立】旋钮，改其一不影响另一个：
//    ① MAP_SCALE    —— 地图大小：圆半径 R + 跟着走的布局内缩
//    ② MARKER_SCALE —— 标记大小：菱形/三角 + 速度矢量线段的长度
//    各值写成【基准绝对值 × 对应旋钮】，基准 = 本文件调好的那套（MAP=1.0 时 R=110）。
//    ⇒ 旋钮一动就知道各项会变成多少，不必反算百分比。
//    ★ 线宽【两个旋钮都不跟】—— 保住 1px/1.5px 才能在任意尺寸下清晰；
//      按比例缩会在尺寸变小时得到亚像素的糊线。
// ────────────────────────────────────────────────────────────
constexpr float MAP_SCALE    = 1.75f;  // ★ 旋钮①：地图大小（1.0 = 基准 R=110）
constexpr float MARKER_SCALE = 1.0f;   // ★ 旋钮②：标记 / 速度线段（1.0 = 基准）

constexpr float R             = 110.f * MAP_SCALE;    // 圆半径（像素）
constexpr float EDGE_PAD      =   8.f * MAP_SCALE;    // 贴边内缩，避免标记压住圆缘
constexpr float SHIP_DIA      =  11.f * MARKER_SCALE; // 舰船/自己/残骸 菱形对角线全长
constexpr float MISSILE_SIZE  =   9.f * MARKER_SCALE; // 导弹 三角边长（略小于菱形 → 一眼可辨）
constexpr float SEL_SCALE     =   2.f;                // 被锁定目标的标记放大倍数
// ── 双击放大 / 自动量程（左键：单击切模式、双击放大）──
constexpr float ZOOM_SCALE    =   2.f;                // 双击后小地图显示尺寸倍数
constexpr float DBLCLICK_S    =   0.2f;               // 双击判定时标（秒）
constexpr float AUTO_ZOOM_IN  =   1.05f;              // 自动量程：需变大时每帧乘
constexpr float AUTO_ZOOM_OUT =   0.95f;              // 自动量程：需变小时每帧乘
constexpr float MODE_LABEL_DY =  14.f;                // “自动/手动”文字距圆下缘
// 小地图点选命中半径（px）：只对在役敌舰生效
constexpr float PICK_R        =  26.f;

// ★ 圆心（x / y）不再是常量：由紧随本命名空间之后的 BottomCenterLayout 按窗口尺寸算出。

constexpr float BORDER_THICK = 2.f;     // 圆缘线宽（两个旋钮都不跟，见上）

// ── 比例尺：等距同心环 + 最内环数值（2026-09-29）──
//   ① 环在【像素】上等距；② 间距对应一个【1-2-5-10 世界距离】的阶梯值，缩放时按阶梯【跳变】；
//   ③ 步长取"能塞下的环数 ≤ SCALE_MAX_RINGS 的最细一档" ⇒ 环数尽量多、绝不超上限；
//   ④ 只【最内环】标数值（numFormat(v,"m",Prefix)），方位固定 = 东偏南 SCALE_LABEL_DEG。
//   ★ 与标记同一映射 ⇒ 第 k 环像素半径 = k × 最内环半径，故其世界距离 = k² × 标注值。
// ★ 上限是【换档信号】：能塞下的环数超过它 → 步长跳到更粗的阶梯档，**不是**拒绝绘制第 N+1 环。
constexpr int   SCALE_MAX_RINGS  = 3;      // 环数上限（超过则换更粗的尺度）
constexpr float SCALE_LABEL_DEG  = 30.f;   // 数值方位：东偏南 30°（0°=+x；屏幕 y 向下 = 南）
constexpr float RING_THICK       = 1.5f;   // 环线宽（不跟旋钮，理由同圆缘）
constexpr unsigned SCALE_TEXT_SIZE = 15;   // 比例尺文字字号

// 量程 = 主视图可见半对角线 × 本系数。★ 这是【距离尺度】不是【尺寸】，两个旋钮都不影响它。
// 改这一个数就能整体调远近（5 = 视野半径的 5 倍，即面积的 25 倍）。
constexpr float MINIMAP_RANGE_FACTOR = 5.f;

// ── 相对速度线段（无箭头）──
// ★ 长度【不随缩放变】：用自己的 m/s→px 尺度，与位置映射（px/m 随 zoom）无关。
//   否则拉远时线段一起缩短 → 快慢根本读不出来。
// ★ 开根 + 封顶：t = min(|v_rel| / VEL_FULL_MPS, 1)，len = VEL_MAX_PX × sqrt(t)。
//   低速仍能看出快慢差异，高速封顶不会捅出圆外。
constexpr float VEL_FULL_MPS = 1000.f;    // 到达满长所需的相对速度 (m/s)
constexpr float VEL_MAX_PX   = 40.f * MARKER_SCALE;   // 满长（跟标记尺寸）
constexpr float VEL_LINE_THICK = 1.6f;    // 线宽（两个旋钮都不跟）
// ★ 线段从标记【外缘】起画，而不是从中心起画：低速时线段本就只有几个像素，
//   从中心起会被菱形/三角整个盖住 → 等于没有。
//   从外缘起则几个像素也能露出来，且不必再塞一个"最小长度"的假常量。
constexpr float VEL_START_PX = 7.f * MARKER_SCALE;    // 线段起点距标记中心的距离
// 相对速度低于此值就不画线段。【标记本身不受影响】—— 慢速目标照样有菱形/三角，
// 不会因为"线短到看不见"而在小地图上消失。
constexpr float VEL_DEADZONE_MPS = 2.f;

// ── 配色 ──
// ★ 小地图仪表盘（圆底 / 圆缘 / 比例环 / 比例数值）一律走同一纸白；
//   ★ 标记配色（自己/敌/残骸/导弹）仍对齐 aimBox。
inline const sf::Color CRT_GREEN = Palette::CRT_GREEN;
inline sf::Color crtGreen(std::uint8_t a) {
    return Palette::alpha(Palette::CRT_GREEN, a);
}
inline const sf::Color BG(crtGreen(Palette::A_SURFACE));       // 圆内底色（低 alpha，不遮标记）
inline const sf::Color BORDER(crtGreen(Palette::A_EMPH));     // 圆缘
inline const sf::Color RING(crtGreen(Palette::A_TRACE));      // 比例尺同心环
inline const sf::Color RING_TEXT(crtGreen(Palette::A_EMPH));  // 比例尺数值文字
// 十字准线（贯穿圆心的水平/垂直基准线）：比比例环再淡一点
constexpr float        CROSS_THICK = 1.5f;   // 线宽（不跟旋钮，理由同圆缘）
inline const sf::Color CROSS(crtGreen(Palette::A_SURFACE));
inline const sf::Color SELF_COLOR    = Palette::alpha(Palette::PLAYER_BLUE, Palette::A_EMPH); // 自己
inline const sf::Color ENEMY_COLOR   = Palette::alpha(Palette::ENEMY_RED, Palette::A_EMPH);   // 敌舰
inline const sf::Color WRECK_COLOR   = Palette::alpha(Palette::WRECK, Palette::A_EMPH);       // 残骸
inline const sf::Color MISSILE_ENEMY = Palette::alpha(Palette::ENEMY_MISSILE, Palette::A_EMPH);// 敌导弹
inline const sf::Color MISSILE_ALLY  = Palette::alpha(Palette::ALLY_MISSILE, Palette::A_EMPH); // 我方导弹

} // namespace MinimapLayout

// ============================================================
// BottomCenterLayout — 屏幕【下方居中】的操船仪表组
// ============================================================
// ★★ 【唯一锚点】= 小地图【圆心】：屏幕横向 MAP_CX_FRAC 处、下缘距窗口 BOTTOM。
//    其余元素（两条竖滑条）一律由锚点【向左】反推 —— 挪小地图 = 整组跟着走。
//    组内容（自左至右）：[功率竖条 Z/X] [加力竖条 LShift/LCtrl] [小地图]
// ★ 窗口宽是运行时量，故这里是函数而非常量。
// ★ 读数（ReadoutLayout）仍挂在小地图右侧，跟随一起移动。
namespace BottomCenterLayout {

constexpr float MAP_CX_FRAC = 0.5f;                            // 锚点横向位置（占窗口宽比例）
constexpr float BOTTOM      = HUDLayout::VSLIDER_BOTTOM_MARGIN;// 整组底边距窗口下缘
constexpr float SLIDER_GAP  = HUDLayout::VSLIDER_COL_GAP;      // 两竖条间距
constexpr float MAP_GAP     = 28.f;                            // 小地图 ↔ 竖条组横向间隔
constexpr float SLIDERS_W   = 2.f * HUDLayout::VSLIDER_BAR_W + SLIDER_GAP;  // 竖条组总宽

// 锚点（小地图圆心）
inline float mapCX(float winW) { return winW * MAP_CX_FRAC; }
inline float mapCY(float winH) { return winH - BOTTOM - MinimapLayout::R; }

// 由锚点反推：竖条组在小地图左侧
inline float slidersLeft(float winW) {
    return mapCX(winW) - MinimapLayout::R - MAP_GAP - SLIDERS_W;
}
inline float pwrX(float winW) { return slidersLeft(winW); }
inline float abX(float winW)  { return slidersLeft(winW) + HUDLayout::VSLIDER_BAR_W + SLIDER_GAP; }

} // namespace BottomCenterLayout

// ============================================================
// ReadoutLayout — 小地图右侧的遥测读数（★ 与小地图【不是同一个模块】）
// ============================================================
// ★ 只画文字（每行 = 标签 + 值），直接 TextRender 到屏幕：无背板 / 无边框。
// ★ 位置【跟小地图走】：左缘 = 圆心 x + 圆半径 + GAP_X；【底边】= 小地图圆【下缘】。
// ★ 行序【自下而上】：行 0 贴最底（紧贴三角形之上），倒序向上堆 —— 即原列表上下倒置。
// ★ 展开/关闭【两种方式并行】（无动画）：
//   · 【悬浮】读数区 → 临时展开；移开就收起。
//   · 【点击】→ 常驻切换锁定/解锁；★ 点击判定范围 = 悬浮范围（同一块矩形）。
//   实际是否展开 = 常驻态 || 悬浮。三角形按【当前实际是否展开】画：
//   展开 = 尖端朝上（Δ）；关闭 = 尖端朝下（▽）。
//   ★ 锁定（常驻展开）时，三角形【下方】再加一条横线，宽 = 三角形底宽。
// ★ 强制行：|加速度| > FORCE_ACCEL_MPS2 时，即使未展开也画出「加速度」那一行。
// ★ 增删行 = 改 ROW_COUNT + LABELS + 绘制处的取值列表，布局自己排。
namespace ReadoutLayout {

constexpr int      ROW_COUNT = 8;      // ★ 行数（须与 LABELS 长度一致）
constexpr int      ROW_SELF  = 2;      // 前 2 行 = 本舰（无锁定目标时【只画这 2 行】）
constexpr float    GAP_X     = 30.f;   // 与小地图圆【右缘】的横向间隔
constexpr float    ROW_H     = 36.f;   // 行高（须 ≥ FONT × 字形高比，否则叠行）
constexpr float    LABEL_W   = 130.f;  // 标签列宽（值自标签右缘起，两端都左对齐）
constexpr unsigned FONT      = 22;     // 字号（TextRender 默认 24）
// ── 底部三角形（指示 + 点击切换展开/关闭；无动画）──
constexpr float    HANDLE_H        = 28.f;    // 句柄带高（占最底部，行块在其上）
constexpr float    HANDLE_TRI_W    = 16.f;    // 三角形底宽
constexpr float    HANDLE_TRI_H    = 13.f;    // 三角形高
constexpr float    HANDLE_LOCK_TH  = 2.f;     // 锁定横线粗细
constexpr float    HANDLE_LOCK_GAP = 4.f;     // 锁定横线距三角形底边的间距
constexpr float    HOVER_W         = 270.f;   // 悬浮/点击判定区宽（覆盖标签列 + 值列）
constexpr float    FORCE_ACCEL_MPS2 = 100.f;  // |加速度| 超过此值 → 强制显示加速度行

// 行序：0-1 = 本舰（加速度 / 引擎功率）；2+ = 锁定目标的运动学（连线正交分解）
inline const char* const LABELS[ROW_COUNT] = {
    "加速度", "引擎功率", "目标距离", "相对速度",
    "接近速度", "水平速度", "最近点时间", "最近点距离",
};

// 配色：纸白（它就在小地图右边 ⇒ 视觉上属于同一块仪表盘）；值比标签亮
inline const sf::Color LABEL(MinimapLayout::crtGreen(Palette::A_LABEL));
inline const sf::Color VALUE(MinimapLayout::crtGreen(Palette::A_EMPH));
// 行 2+ = 锁定敌舰（威胁信息 ⇒ 信号红）
inline const sf::Color TARGET_LABEL(Palette::alpha(Palette::DANGER, Palette::A_LABEL));
inline const sf::Color TARGET_VALUE(Palette::alpha(Palette::DANGER, Palette::A_EMPH));

} // namespace ReadoutLayout

// ============================================================
// DamagePreviewLayout — 右下角护甲/模块损伤示意图
// ============================================================
// ★ 与主视图【同一个渲染器】，只是换了意图（ShipRenderStyle::DamageSchematic）：
//   全套换色（甲带 绿-黄-红 / 模块与煰管 绿-红），不压暗、不混烧灼；
//   背景（体积填充）配色照旧。
// ★ 视图【只平移、不旋转】：船保持自身朝向，枢轴框在面板中心 → 原模原样。
//   （视图绕中心转会画出圆弧 —— 枢轴不是几何中心，转起来就晃。）
// ★ 显示范围 = 甲方【本地包围盒对角线】× LOCAL_FIT：本地量旋转无关 ⇒ 转起来不"呼吸"，
//   且任意朝向都塞得下。方形面板 + 方形视图 ⇒ 不拉伸。
// ★ 无背板、无边框：直接叠在场景上（只有船体本身）。
namespace DamagePreviewLayout {

constexpr float PANEL         = 420.f;   // 面板边长（正方形）
constexpr float RIGHT_MARGIN  =  40.f;   // 面板右缘距窗口右缘
constexpr float BOTTOM_MARGIN =  40.f;   // 面板下缘距窗口下缘
constexpr float LOCAL_FIT     = 1.05f;   // 视图跨度 = 本地包围盒对角线 × 本裕量

// ── 损坏模块列表：在预览面板【左侧】，底边与面板下缘对齐，逐行【向上】生长 ──
constexpr float    LIST_W   = 300.f;  // 列表宽（右缘贴面板左缘 − LIST_GAP）
constexpr float    LIST_GAP =  14.f;  // 列表右缘 ↔ 预览面板左缘的横向间距
constexpr float    ROW_H    = 32.f;   // 行高（= FONT × 1.3）
constexpr unsigned FONT     = 20;     // 字号（TextRender 默认 24）

} // namespace DamagePreviewLayout
// ============================================================
// AmmoSelectLayout — 右下角：弹种切换 + 备弹显示（AmmoSelectWidget）
// ============================================================
// ★ 放在【左下角】：左缘距窗口左缘 LEFT_MARGIN，底边距窗口下缘 BOTTOM_MARGIN；向上展开。
// ★ 每条 = 裬底（半透明）+ 填充 = 余量/容量；头行另带"数目/总数"与"比例%"文字。
namespace AmmoSelectLayout {

// ── 两列并排（左 = 拦截弹 / 近防炮，右 = 主炮 / 反舰弹）；每列宽 = WIDTH ──
constexpr float WIDTH         = 380.f;  // 【列】宽（= 大条宽）
constexpr float COL_GAP       = 48.f;   // 两列之间的间距
constexpr float LEFT_MARGIN   = HUDLayout::RKP_CONTENT_X;   // 左缘距窗口左缘 = 左上栏位面板内容左缘（两处对齐）
constexpr float BOTTOM_MARGIN = 36.f;   // 底边距窗口下缘
constexpr float BIG_H         = 13.f;   // 大条高
constexpr float SMALL_H       = 7.f;    // 小条高
constexpr float LINE_H        = 24.f;   // 文字行高
constexpr float TITLE_H       = 32.f;   // 组标题行高
constexpr float BIG_GAP       = 8.f;    // 大条与小条行的间距
constexpr float GROUP_GAP     = 16.f;   // 组间距
// ★ 每组占【固定高度】（无项的组也照样占位）⇒ 两列底边对齐（CIWS 空组"下面留空"）。
// ★ 首行 =【模块类型(组标题) + 当前弹种】同一行 —— 折叠/展开两态都是这个头行（高 TITLE_H）。
constexpr float GROUP_H = TITLE_H + LINE_H + BIG_H + BIG_GAP + LINE_H + SMALL_H;
// ★ 头行【两列固定 x】：模块类型占固定宽，弹种名从固定位置起 ⇒ 同列上下对齐
//   （不能按类型实测宽度去推弹种名的 x —— 那样 "主炮" 与 "反舰弹" 的弹种名会错开）。
constexpr float HDR_TYPE_W = 84.f;   // 【模块类型】预留宽度（弹种名从 barX + 本值起）
// ★ 折叠态（默认）：头行 + 当前备弹条 + 模式按钮(手动/自动/关闭)。
//   鼠标划过该列 → 该列【向上展开】为上面 GROUP_H 那套完整布局
//   （头行(含数目/总数) + 百分比 / 弹种切换小条 / 模式按钮）。
constexpr float GROUP_H_COLLAPSED = TITLE_H + BIG_H;
// 小条【并排一行，左对齐，hitbox 之间无空隙】：
//   hitbox 宽 = min(列宽 / 小条数, 列宽 × SMALL_MAX_W_RATIO)   ← 1/3 上限加在【hitbox】上
//   条宽     = hitbox 宽 × (1 − SMALL_SAFE_RATIO)（左缘贴 hitbox 左缘，右侧留安全余量）
constexpr float SMALL_SAFE_RATIO  = 1.f / 8.f;  // 滑动条相对 hitbox 右侧留出的安全余量比例
constexpr float SMALL_MAX_W_RATIO = 1.f / 3.f;  // 【hitbox】宽度上限（占列宽的比例）

// ── 模式按钮：贴在大条右侧；【无边框】，文字 = 状态色实色，背景 = 同色低 alpha ──
constexpr float MODE_BTN_W    = 62.f;   // 按钮宽
constexpr float MODE_BTN_H    = 28.f;   // 按钮高
constexpr float MODE_BTN_GAP  = 10.f;   // 与大条之间的横向间隔
// 分段大条（CIWS）：段与段之间的空隙（各段【独立衬底】⇒ 一眼看出分了几门）
constexpr float SEG_GAP       = 3.f;
// ★ 运行期可写（Palette::A_* 会由启动引导覆盖）⇒ 不能是 constexpr
inline const std::uint8_t MODE_BG_ALPHA       = Palette::A_SURFACE; // 按钮背景 alpha（同色）
inline const std::uint8_t MODE_BG_ALPHA_HOVER = Palette::A_TRACE;   // 悬停时背景 alpha
inline const char* const MODE_LABEL[3] = { "MAN", "AUTO", "OFF" };   // 下标 = EngageMode
inline const sf::Color MODE_COLOR[3] = {
    Palette::WHITE,       // 手动：白
    Palette::MODE_AUTO,   // 自动：白（单色体系的强调）
    Palette::DANGER,      // 关闭：红
};

constexpr unsigned TITLE_SIZE = 20;     // 组标题字号
constexpr unsigned NAME_SIZE  = 18;     // 弹种名字号
constexpr unsigned NUM_SIZE   = 15;     // 数目/比例字号
constexpr unsigned MODE_SIZE  = 13;     // 模式按钮字号

// ★ 基色 = Palette::INSTRUMENT（屏幕下方一组）。
//   常态：标题 / 弹种名 / 数值 / 条填充 = 第三档（A_LABEL）——整块一起压暗一档；
//   数值变化：文字 + 条（含封口）一起抬到第四档（FLASH_COLOR = A_EMPH）。
//   ★ 不能只抬文字：条身/封口必须跟同一档，否则"高亮"只有字在动、条不动。
inline const sf::Color TITLE_TEXT   = Palette::alpha(Palette::INSTRUMENT, Palette::A_LABEL); // 组标题
inline const sf::Color NAME_TEXT    = Palette::alpha(Palette::INSTRUMENT, Palette::A_LABEL); // 弹种名（常态）
inline const sf::Color NAME_HOVER   = Palette::INSTRUMENT; // 弹种名（悬停，不透明）
inline const sf::Color NUM_TEXT     = Palette::alpha(Palette::INSTRUMENT, Palette::A_LABEL); // 数目/总数、比例%（常态）
inline const sf::Color BAR_BACKING  = Palette::alpha(Palette::INSTRUMENT, Palette::A_SURFACE); // 条衬底
inline const sf::Color BAR_FILL     = Palette::alpha(Palette::INSTRUMENT, Palette::A_LABEL);   // 小条填充（常态）
inline const sf::Color BAR_FILL_BIG = Palette::alpha(Palette::INSTRUMENT, Palette::A_LABEL);   // 大条填充（常态）

// ★ 栏位失能（被打爆）：条与文字【整体换红并降档】——
//   条衬底取一档，其余（条填充 + 全部文字）取二档，不走三档。
inline const sf::Color BAR_BACKING_DEAD = Palette::alpha(Palette::RED, Palette::A_SURFACE); // 条衬底（一档）
inline const sf::Color DEAD_FG          = Palette::alpha(Palette::RED, Palette::A_TRACE);   // 条填充 + 全部文字（二档）

// ── 数值变化高亮：ammo 变化后 FLASH_SECONDS 内，该【条填充 + 名字/数字文字】改用强调色 ──
constexpr float        FLASH_SECONDS = 0.5f;
inline const sf::Color FLASH_COLOR   = Palette::alpha(Palette::INSTRUMENT, Palette::A_EMPH);

// ── 条刻度封口（与竖滑条同一套语言）：两端堵头 + 当前位置封口 ──
//   ★ 长度按【条厚】算：两端 = 条厚 × 1.5，当前位置 = 条厚 × 1.2；线宽 2px。
//   ★ 颜色取【当前条色】（常态第三档 / 闪烁第四档 / 失能红），不用固定色。
constexpr float BAR_CAP_SIDE  = 1.5f;   // 两端堵头长度 ÷ 条厚
constexpr float BAR_CAP_VALUE = 1.2f;   // 当前位置封口长度 ÷ 条厚
constexpr float BAR_CAP_W     = 2.f;    // 封口线宽（水平条的竖线宽）

} // namespace AmmoSelectLayout