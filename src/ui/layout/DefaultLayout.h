#pragma once
#include <SFML/Graphics.hpp>
#include <cstdint>
#include "CommonLayout.h"   // 跨页共用色（PLAYER_BLUE）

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

// ── 左上角：合并栏位面板（反应堆 / 运动学）：左列栏位项、右列内容（纵向堆叠）──
//   ★ 坐标为内容坐标（= 屏幕坐标 − 窗口拖动位移），与 HudWindow 内容渲染一致。
constexpr float LEFT_READOUT_DY = 75.f; // 行高（滑条+标签整体堆叠间距）
constexpr float LOGBAR_H = 16.f;        // 对数条高度（流率/功率/压强）
constexpr float RKP_TAB_X = 40.f;       // 栏位项左缘
constexpr float RKP_TAB_W = 104.f;      // 栏位项命中区宽（无底色，仅决定点击范围/文字居中）
constexpr float RKP_TAB_H = 32.f;       // 栏位项命中区高
constexpr float RKP_TAB_DY = 46.f;      // 栏位项纵向间距
constexpr float RKP_CONTENT_X = 150.f;  // 内容列左缘
constexpr float RKP_TOP_Y = 74.f;       // 内容首行 y（使框顶紧贴窗口上缘 = 0）
constexpr float RKP_CHART_GAP = 10.f;   // 图与图之间的间隙
// 图后接【滑条/对数条行】的间隙（滑条标签浮在条上方，沿用图-图小间隙会压到图例）
constexpr float RKP_CHART_ROW_GAP = 40.f;   // ≈ 32(T0_LABEL_DY) + 8
constexpr float RKP_NUM_ROW_H = 26.f;   // 纯数字行高
constexpr float RKP_NUM_LABEL_W = 84.f; // 数字行标签列宽（值自标签右缘起）
constexpr float RKP_WIN_W = 620.f;      // 窗口内容基区宽（图表 + 右侧刻度数字 + 余量）
// 栏位项（无底色）三态文字色：常态暗、悬浮亮、展开高亮
inline const sf::Color RKP_TAB_IDLE_TEXT(150, 160, 180, 220);
inline const sf::Color RKP_TAB_HOVER_TEXT(255, 255, 255, 255);
inline const sf::Color RKP_TAB_ACTIVE_TEXT(CommonLayout::playerBlueAlpha(255));   // 展开高亮 = 玩家蓝

// ── 横向血条尺寸（左上合并栏位面板的滑条用）──
constexpr float SLIDER_BAR_W = 240.f;  // 血条宽
constexpr float SLIDER_BAR_H = 16.f;   // 血条高

// ── 左下角：竖版滑条组（自下而上填充，手动排布可微调）──
// 各竖条下缘由 layoutForWindow 按 VSLIDER_BOTTOM_MARGIN 左下锚定，不在此写死
constexpr float VSLIDER_X0      = 80.f;   // 第一根竖条左缘 x（须留出左侧文字列宽度）
constexpr float VSLIDER_BAR_W   = 30.f;   // 竖条宽
constexpr float VSLIDER_BAR_H   = 280.f;  // 竖条高
constexpr float VSLIDER_COL_GAP = 90.f;   // 相邻竖条的列间距（须容下左侧文字列）
constexpr float VSLIDER_BOTTOM_MARGIN = 40.f; // 竖条下缘距窗口下缘

// ── 滑条颜色（统一在此改配色；alpha 维持原值）──
inline const sf::Color SLIDER_BACKING(255, 255, 255, 30); // 衬底（半透明）
inline const sf::Color SLIDER_BAR(255, 255, 255, 120);    // 血条
inline const sf::Color
    SLIDER_PENDING(255, 255, 255,
                   255); // 待发/目标条（-10→Uint8 246，接近不透明白）
inline const sf::Color SLIDER_VALUE(255, 255, 255, 196);     // 当前值文本
inline const sf::Color SLIDER_VALUE_HIGHLIGHT(255, 255, 255, 255);     // 当前值文本
inline const sf::Color SLIDER_LIMIT(255, 255, 255, 150);     // 上下限文本
inline const sf::Color SLIDER_TICK_LINE(255, 255, 255, 120); // LogBar 刻度线
inline const sf::Color SLIDER_TICK_TEXT(255, 255, 255, 150); // LogBar 刻度标签
inline const sf::Color SLIDER_LABEL(255, 255, 255,
                                    255); // 滑动条标签（构造时赋值，不动态改）
inline const sf::Color LOGBAR_LABEL(255, 255, 255,
                                    255); // 对数条标签（构造时赋值，不动态改）

// ── 右上角：反应堆车钟（布局/手感常量见 layout/TelegraphLayout.h）──

// ── 可折叠信息窗（HudWindow）──
// 每个可拖拽信息框顶部有一条无装饰标题栏（仅标题文字 + 右侧斜切三角按钮），
// 点击三角平滑折叠/展开（折叠后只剩标题栏高度）。
constexpr float HUD_WINDOW_PAD =
    10.f; // 框相对内容基区的外扩（框边 = 基区 - 此值）
constexpr float HUD_SNAP_DISTANCE = 60.f;   // 拖动松手时距窗口边缘多近自动吸附
constexpr float HUD_TITLE_H = 24.f;         // 标题栏高度（折叠后框高）
constexpr unsigned int HUD_TITLE_FONT = 18; // 标题文字字号
constexpr float HUD_TITLE_TEXT_DX = 10.f;   // 标题文字距标题栏左缘
constexpr float HUD_FOLD_SECONDS = 0.18f;   // 折叠/展开动画时长（秒）
constexpr float HUD_ARROW_W = 12.f;        // 斜切三角宽
constexpr float HUD_ARROW_H = 12.f;        // 斜切三角高
constexpr float HUD_ARROW_MARGIN = 8.f;    // 三角距标题栏右缘
// 锁定按钮（位于折叠三角左侧；锁定 = 不可拖动，默认锁定）
constexpr float HUD_LOCK_W = 12.f;         // 锁按钮宽
constexpr float HUD_LOCK_H = 12.f;         // 锁按钮高
constexpr float HUD_LOCK_GAP = 8.f;        // 锁与折叠三角的间距
inline const sf::Color HUD_LOCK_ON(255, 255, 255, 235);   // 锁定（白）
inline const sf::Color HUD_LOCK_OFF(140, 150, 170, 150);  // 解锁（暗）
inline const sf::Color HUD_TITLE_TEXT(230, 235, 245, 230); // 标题文字
inline const sf::Color HUD_ARROW(200, 210, 225, 220);      // 斜切三角
// 信息窗背景（alpha 由 HUD_WINDOW_ALPHA 统一控制，见本文件顶部）
inline const sf::Color HUD_BOX(128, 128, 128, HUD_WINDOW_ALPHA);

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
constexpr float FPS_BOTTOM_MARGIN = 50.f; // FPS 距下缘（底部居中）

// ── 颜色 ──
inline const sf::Color TEXT_NORMAL(255, 255, 255, 255);
inline const sf::Color TEXT_DANGER(255, 80, 80, 255);
inline const sf::Color TEXT_OK(80, 255, 120, 255);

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
constexpr float MAP_SCALE    = 1.5f;   // ★ 旋钮①：地图大小（1.0 = 基准 R=110）
constexpr float MARKER_SCALE = 0.5f;   // ★ 旋钮②：标记 / 速度线段（1.0 = 基准）

constexpr float R             = 110.f * MAP_SCALE;    // 圆半径（像素）
constexpr float BOTTOM_MARGIN =  20.f * MAP_SCALE;    // 圆【下缘】距窗口下缘
constexpr float EDGE_PAD      =   8.f * MAP_SCALE;    // 贴边内缩，避免标记压住圆缘
constexpr float SHIP_DIA      =  11.f * MARKER_SCALE; // 舰船/自己/残骸 菱形对角线全长
constexpr float MISSILE_SIZE  =   9.f * MARKER_SCALE; // 导弹 三角边长（略小于菱形 → 一眼可辨）

// 圆心 x：锚在左下【竖滑条组】的右侧（加力条右缘 + LEFT_GAP + 半径），不再水平居中。
// ★ 直接引用 HUDLayout 的竖滑条常量 ⇒ 以后挪滑条，小地图自动跟着走。
constexpr float LEFT_GAP = 28.f;   // 与竖滑条组的横向间隔
constexpr float CX = HUDLayout::VSLIDER_X0 + 2.f * HUDLayout::VSLIDER_BAR_W
                   + HUDLayout::VSLIDER_COL_GAP + LEFT_GAP + R;

constexpr float BORDER_THICK = 3.f;     // 圆缘线宽（两个旋钮都不跟，见上）

// ── 比例尺：等距同心环 + 最内环数值（2026-09-29）──
//   ① 环在【像素】上等距；② 间距对应一个【1-2-5-10 世界距离】的阶梯值，缩放时按阶梯【跳变】；
//   ③ 步长取"能塞下的环数 ≤ SCALE_MAX_RINGS 的最细一档" ⇒ 环数尽量多、绝不超上限；
//   ④ 只【最内环】标数值（numFormat(v,"m",Prefix)），方位固定 = 东偏南 SCALE_LABEL_DEG。
//   ★ 与标记同一映射 ⇒ 第 k 环像素半径 = k × 最内环半径，故其世界距离 = k² × 标注值。
// ★ 上限是【换档信号】：能塞下的环数超过它 → 步长跳到更粗的阶梯档，**不是**拒绝绘制第 N+1 环。
constexpr int   SCALE_MAX_RINGS  = 4;      // 环数上限（超过则换更粗的尺度）
constexpr float SCALE_LABEL_DEG  = 30.f;   // 数值方位：东偏南 30°（0°=+x；屏幕 y 向下 = 南）
constexpr float RING_THICK       = 2.f;    // 环线宽（不跟旋钮，理由同圆缘）
constexpr unsigned SCALE_TEXT_SIZE = 16;   // 比例尺文字字号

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
constexpr float VEL_LINE_THICK = 1.5f;    // 线宽（两个旋钮都不跟）
// ★ 线段从标记【外缘】起画，而不是从中心起画：低速时线段本就只有几个像素，
//   从中心起会被菱形/三角整个盖住 → 等于没有。
//   从外缘起则几个像素也能露出来，且不必再塞一个"最小长度"的假常量。
constexpr float VEL_START_PX = 7.f * MARKER_SCALE;    // 线段起点距标记中心的距离
// 相对速度低于此值就不画线段。【标记本身不受影响】—— 慢速目标照样有菱形/三角，
// 不会因为"线短到看不见"而在小地图上消失。
constexpr float VEL_DEADZONE_MPS = 2.f;

// ── 配色 ──
// ★ 小地图仪表盘（圆底 / 圆缘 / 比例环 / 比例数值）一律走同一个绿 (90,219,120) = #5ADB78
//   —— 同一色相，各处只有 alpha 不同（用户定 2026-09-29）。
//   ★ 标记配色（自己/敌/残骸/导弹）仍对齐 aimBox，不在此列。
inline const sf::Color CRT_GREEN(90, 219, 120);
inline sf::Color crtGreen(std::uint8_t a) {
    return sf::Color(CRT_GREEN.r, CRT_GREEN.g, CRT_GREEN.b, a);
}
inline const sf::Color BG(crtGreen(30));          // 圆内底色（低 alpha，不遮标记）
inline const sf::Color BORDER(crtGreen(255));     // 圆缘（100% alpha）
inline const sf::Color RING(crtGreen(90));        // 比例尺同心环
inline const sf::Color RING_TEXT(crtGreen(235));  // 比例尺数值文字
// 十字准线（贯穿圆心的水平/垂直基准线）：比比例环再淡一点 —— 它贯穿整幅图，别抢标记
constexpr float        CROSS_THICK = 2.f;   // 线宽（不跟旋钮，理由同圆缘）
constexpr std::uint8_t CROSS_ALPHA = 60;
inline const sf::Color CROSS(crtGreen(CROSS_ALPHA));
inline const sf::Color SELF_COLOR(51, 153, 255, 235);    // 自己（蓝，同 playerBox = CommonLayout::PLAYER_BLUE）
inline const sf::Color ENEMY_COLOR(255, 0, 0, 235);      // 敌舰（红，同 enemyAimBox）
inline const sf::Color WRECK_COLOR(255, 255, 255, 200);  // 残骸（白，同 debrisBox）
inline const sf::Color MISSILE_ENEMY(255, 255, 0, 235);  // 敌导弹（黄，同 enemyMissileAimBox 基色）
inline const sf::Color MISSILE_ALLY(0, 200, 0, 235);     // 我方导弹（绿，同 playerMissileBox）

} // namespace MinimapLayout

// ============================================================
// ReadoutLayout — 小地图右侧的遥测读数（★ 与小地图【不是同一个模块】）
// ============================================================
// ★ 只画文字（每行 = 标签 + 值），直接 TextRender 到屏幕：无背板 / 无边框 / 无交互。
//   取数也独立 —— 一半来自遥测快照（本舰），一半来自火控的锁定目标，小地图一个都不用。
// ★ 位置【跟小地图走】：左缘 = 圆心 x + 圆半径 + GAP_X，首行上缘 = 圆上缘。
// ★ 增删行 = 改 ROW_COUNT + LABELS + 绘制处的取值列表，布局自己排。
namespace ReadoutLayout {

constexpr int      ROW_COUNT = 8;      // ★ 行数（须与 LABELS 长度一致）
constexpr int      ROW_SELF  = 2;      // 前 2 行 = 本舰（无锁定目标时【只画这 2 行】）
constexpr float    GAP_X     = 24.f;   // 与小地图圆【右缘】的横向间隔
constexpr float    ROW_H     = 28.f;   // 行高（须 ≥ FONT × 字形高比，否则叠行）
constexpr float    LABEL_W   = 120.f;  // 标签列宽（值自标签右缘起，两端都左对齐）
constexpr unsigned FONT      = 20;     // 字号（TextRender 默认 24）

// 行序：0-1 = 本舰（加速度 / 引擎功率）；2+ = 锁定目标的运动学（连线正交分解）
inline const char* const LABELS[ROW_COUNT] = {
    "加速度", "引擎功率", "目标距离", "相对速度",
    "接近速度", "水平速度", "最近点时间", "最近点距离",
};

// 配色：沿用雷达绿（它就在小地图右边 ⇒ 视觉上属于同一块仪表盘）；值比标签亮
inline const sf::Color LABEL(MinimapLayout::crtGreen(150));
inline const sf::Color VALUE(MinimapLayout::crtGreen(235));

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

constexpr float PANEL         = 340.f;   // 面板边长（正方形）
constexpr float RIGHT_MARGIN  =  24.f;   // 面板右缘距窗口右缘
constexpr float BOTTOM_MARGIN =  24.f;   // 面板下缘距窗口下缘
constexpr float LOCAL_FIT     = 1.05f;   // 视图跨度 = 本地包围盒对角线 × 本裕量

// ── 损坏模块列表（底部对齐、向上生长，贴在预览面板上方）──
// ★ ROW_H 与 FONT 必须同步：行高小于字形高度就会叠行。
constexpr float    ROW_H    = 27.f;   // 行高（= FONT × 1.3）
constexpr float    LIST_GAP =  6.f;   // 列表底缘与预览面板上缘的间距
constexpr unsigned FONT     = 21;     // 字号（TextRender 默认 24）

} // namespace DamagePreviewLayout
// ============================================================
// AmmoSelectLayout — 右下角：弹种切换 + 备弹显示（AmmoSelectWidget）
// ============================================================
// ★ 放在【损伤示意图左侧】：右缘距损伤图左缘 GAP_TO_DAMAGE，底边与损伤图同 BOTTOM_MARGIN。
// ★ 每条 = 衬底（半透明）+ 填充 = 余量/容量；大条另带“数目/总数”与“比例%”两行文字。
namespace AmmoSelectLayout {

// ── 两列并排（左 = 拦截弹 / CIWS，右 = 主炮 / 反舰弹）；每列宽 = WIDTH ──
constexpr float WIDTH         = 360.f;  // 【列】宽（= 大条宽）
constexpr float COL_GAP       = 24.f;   // 两列之间的间距
constexpr float GAP_TO_DAMAGE = 24.f;   // 与损伤示意图左缘的间距
constexpr float BOTTOM_MARGIN = 24.f;   // 底边距窗口下缘（与损伤示意图一致）
constexpr float BIG_H         = 26.f;   // 大条高
constexpr float SMALL_H       = 12.f;   // 小条高
constexpr float LINE_H        = 22.f;   // 文字行高
constexpr float TITLE_H       = 28.f;   // 组标题行高
constexpr float BIG_GAP       = 10.f;   // 大条与小条行的间距
constexpr float GROUP_GAP     = 18.f;   // 组间距
// ★ 每组占【固定高度】（无项的组也照样占位）⇒ 两列底边对齐（CIWS 空组"下面留空"）。
constexpr float GROUP_H = TITLE_H + LINE_H * 2.f + BIG_H + BIG_GAP + LINE_H + SMALL_H;
// 小条【并排一行，左对齐，hitbox 之间无空隙】：
//   hitbox 宽 = min(列宽 / 小条数, 列宽 × SMALL_MAX_W_RATIO)   ← 1/3 上限加在【hitbox】上
//   条宽     = hitbox 宽 × (1 − SMALL_SAFE_RATIO)（左缘贴 hitbox 左缘，右侧留安全余量）
constexpr float SMALL_SAFE_RATIO  = 1.f / 8.f;  // 滑动条相对 hitbox 右侧留出的安全余量比例
constexpr float SMALL_MAX_W_RATIO = 1.f / 3.f;  // 【hitbox】宽度上限（占列宽的比例）

// ── 模式按钮：贴在大条右侧；【无边框】，文字 = 状态色实色，背景 = 同色低 alpha ──
constexpr float MODE_BTN_W    = 56.f;   // 按钮宽
constexpr float MODE_BTN_H    = 22.f;   // 按钮高
constexpr float MODE_BTN_GAP  = 8.f;    // 与大条之间的横向间隔
// 分段大条（CIWS）：段与段之间的空隙（各段【独立衬底】⇒ 一眼看出分了几门）
constexpr float SEG_GAP       = 3.f;
constexpr std::uint8_t MODE_BG_ALPHA       = 55;    // 按钮背景 alpha（同色）
constexpr std::uint8_t MODE_BG_ALPHA_HOVER = 110;   // 悬停时背景 alpha
inline const char* const MODE_LABEL[3] = { "手动", "自动", "关闭" };   // 下标 = EngageMode
inline const sf::Color MODE_COLOR[3] = {
    sf::Color(255, 255, 255),   // 手动：白
    sf::Color( 80, 220, 120),   // 自动：绿
    sf::Color(255,  80,  80),   // 关闭：红
};

constexpr unsigned TITLE_SIZE = 20;     // 组标题字号
constexpr unsigned NAME_SIZE  = 18;     // 弹种名字号
constexpr unsigned NUM_SIZE   = 16;     // 数目/比例字号
constexpr unsigned MODE_SIZE  = 15;     // 模式按钮字号

inline const sf::Color TITLE_TEXT(150, 160, 180, 220);   // 组标题
inline const sf::Color NAME_TEXT(255, 255, 255, 255);    // 弹种名
inline const sf::Color NAME_HOVER(CommonLayout::playerBlueAlpha(255));   // 弹种名（悬停）= 玩家蓝
inline const sf::Color NUM_TEXT(255, 255, 255, 196);     // 数目/总数、比例%
inline const sf::Color BAR_BACKING(255, 255, 255, 30);   // 条衬底
inline const sf::Color BAR_FILL(255, 255, 255, 120);     // 小条填充
inline const sf::Color BAR_FILL_BIG(CommonLayout::playerBlueAlpha(170)); // 大条填充（选中高亮）= 玩家蓝

} // namespace AmmoSelectLayout