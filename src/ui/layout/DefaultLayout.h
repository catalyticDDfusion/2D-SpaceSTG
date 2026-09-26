#pragma once
#include <SFML/Graphics.hpp>
#include <cstddef>
#include <cstdint>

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

// ── 左上角：状态读数 ──
constexpr float LEFT_READOUT_X = 40.f;
constexpr float LEFT_READOUT_Y0 = 74.f; // 内容首行 y（使框顶紧贴窗口上缘 = 0）
constexpr float LEFT_READOUT_DY = 75.f; // 行高（滑条+标签整体堆叠间距）
constexpr float LOGBAR_H = 16.f;        // 对数条高度（流率/功率/压强）

// ── 左下角：滑条组（横向半透明血条，手动排布可微调）──
constexpr float SLIDER_X0 = 40.f;      // 血条左上角 x
constexpr float SLIDER_BAR_W = 240.f;  // 血条宽
constexpr float SLIDER_BAR_H = 16.f;   // 血条高
constexpr float SLIDER_ROW_GAP = 75.f; // 纵向堆叠行距
// 各滑条 Y 由 layoutForWindow 按 SLIDER_BOTTOM_MARGIN 左下锚定，不在此写死

// ── 滑条颜色（统一在此改配色；alpha 维持原值）──
inline const sf::Color SLIDER_BACKING(255, 255, 255, 30); // 衬底（半透明）
inline const sf::Color SLIDER_BAR(255, 255, 255, 120);    // 血条
inline const sf::Color
    SLIDER_PENDING(255, 255, 255,
                   255); // 待发/目标条（-10→Uint8 246，接近不透明白）
inline const sf::Color SLIDER_TRI(255, 255, 255, 255);       // 指示三角
inline const sf::Color SLIDER_VALUE(255, 255, 255, 196);     // 当前值文本
inline const sf::Color SLIDER_LIMIT(255, 255, 255, 150);     // 上下限文本
inline const sf::Color SLIDER_TICK_LINE(255, 255, 255, 120); // LogBar 刻度线
inline const sf::Color SLIDER_TICK_TEXT(255, 255, 255, 150); // LogBar 刻度标签
inline const sf::Color SLIDER_LABEL(255, 255, 255,
                                    255); // 滑动条标签（构造时赋值，不动态改）
inline const sf::Color LOGBAR_LABEL(255, 255, 255,
                                    255); // 对数条标签（构造时赋值，不动态改）

// ── 右上角：反应堆车钟（布局/手感常量见 layout/TelegraphLayout.h）──

// ── 左侧第二列：弹药面板（行数由舰艇配置驱动，默认折叠）──
constexpr float AMMO_LEFT_X =
    520.f; // 弹药血条左锚定 x（标签在血条左侧，需留出空间）
constexpr float AMMO_TOP_Y = 74.f;   // 面板顶部锚定 y（使框顶紧贴窗口上缘 = 0）
constexpr float AMMO_ROW_GAP = 60.f; // 行距
constexpr float AMMO_BAR_W = 140.f;  // 血条宽
constexpr float AMMO_BAR_H = 10.f;   // 血条高
// ── 右下角：武器选择框（点击直接选中弹种/槽位）──
// 每行 = 一个可选项：主炮段列出首门主炮的各槽，导弹段列出各弹种。
// 高亮行 = 当前选中；无余量的行变暗且不可点。
// ★ 行内形态按手绘草图：左 = 弹种名，中 = 竖直余量条，右 = 三行数字（总量 / 余量 / 百分比）。
//   （原先是"弹种名 + 内联余量"挤成一行文字，草图画的是分列排版）
constexpr float WEAPON_BOX_W = 300.f;           // 框宽（比纯文字版宽：多出竖条列 + 数字列）
constexpr float WEAPON_BOX_ROW_H = 46.f;        // 选项行高（要容纳竖条与三行数字）
constexpr float WEAPON_BOX_HEADER_H = 24.f;     // 段标题行高（只有文字，保持紧凑）
constexpr float WEAPON_BOX_PAD = 8.f;           // 框内边距（左右/上下）
constexpr float WEAPON_BOX_ROW_PAD = 4.f;       // 行内容距行矩形左右缘
constexpr float WEAPON_BOX_MARGIN = 12.f;       // 框距窗口下缘/右缘
constexpr float WEAPON_BOX_GROUP_GAP = 8.f;     // 段标题前额外空档（主炮段与导弹段之间）
constexpr unsigned WEAPON_BOX_FONT = 18;        // 选项行字号
constexpr unsigned WEAPON_BOX_HEADER_FONT = 18; // 段标题字号
// 竖直余量条（草图行中间那根）：填充自底部往上长
constexpr float WEAPON_BOX_BAR_W = 7.f;         // 条宽
constexpr float WEAPON_BOX_BAR_INSET = 5.f;     // 条距行矩形上下缘
constexpr float WEAPON_BOX_BAR_GAP = 6.f;       // 条与数字列的间距
// 数字列（草图行右侧三行：总量 / 余量 / 百分比）
constexpr float WEAPON_BOX_NUM_W = 76.f;        // 列宽
constexpr unsigned WEAPON_BOX_NUM_FONT = 13;    // 数字字号
// 图标列（武器用小图标表示；缺图时画占位符）
// ★ 图标文件约定：assets/icons/<显示名>.png
//   显示名 = 行标签（主炮取弹药名如 AP / Nuke；导弹取弹型名如 NASV / KEIV / FRGV）。
//   文件缺失只影响该行（画占位符），不影响其它行，也不需要改代码。
constexpr float WEAPON_BOX_ICON = 24.f;         // 图标框边长
constexpr float WEAPON_BOX_ICON_GAP = 6.f;      // 图标与弹种名的间距
// 滚轮滑动（手绘参考："武器选择框，滚轮+数字" / 草图批注"放不下这么多弹种可以改成滑动的?"）
// ★ 框高不再随内容无限增长：超过 MAX_H 就固定住，多出来的靠滚轮看。
constexpr float WEAPON_BOX_MAX_H = 420.f;        // 框高上限（超出即出现滚动）
constexpr float WEAPON_BOX_SCROLL_STEP = 48.f;   // 一格滚轮的位移（≈ 一行高）
constexpr float WEAPON_BOX_SCROLLBAR_W = 2.f;    // 滚动指示条宽

inline const sf::Color WEAPON_BOX_BORDER(200, 210, 225, 90);   // 外框
inline const sf::Color WEAPON_BOX_TEXT(200, 210, 225, 200);    // 普通行
inline const sf::Color WEAPON_BOX_DIM(140, 150, 170, 140);     // 无余量行
inline const sf::Color WEAPON_BOX_SEL(120, 200, 255, 255);     // 当前选中行文字
inline const sf::Color WEAPON_BOX_SEL_BG(120, 200, 255, 40);   // 当前选中行底色
inline const sf::Color WEAPON_BOX_HOVER(255, 255, 255, 25);    // 悬停行底色
inline const sf::Color WEAPON_BOX_SECTION(160, 175, 195, 180); // 段标题（主炮/导弹）
inline const sf::Color WEAPON_BOX_BAR_BG(200, 210, 225, 45);   // 竖条衬底
inline const sf::Color WEAPON_BOX_BAR_FILL(200, 210, 225, 190);// 竖条余量填充
inline const sf::Color WEAPON_BOX_SCROLLBAR(200, 210, 225, 120);// 滚动指示条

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

// ── FPS 显示（顶部居中，位置由 layoutForWindow 计算）──

// ── 四角锚定边距（相对窗口边缘的像素偏移；UI 固定像素不随窗口缩放）──
// 设计参照 1600×1200，各角元素从边缘反推：右下角 = (1600-1400, 1200-1040) 等。
// layoutForWindow 用 winSize − 边距 得到实际锚定坐标，左上角元素保持绝对偏移。
constexpr float SLIDER_BOTTOM_MARGIN =
    40.f; // 左下角滑条组距下缘（使框底紧贴窗口下缘 = H）
constexpr float FPS_TOP_Y = 28.f; // FPS 顶部居中 y（底部正中已让给贴地小地图）

// ── 准星旁读数（草图：指针附近显示当前弹种与余量）──
// 跟随鼠标绘制，故只有相对偏移，没有绝对位置 → 不进 layoutForWindow。
constexpr float CURSOR_READOUT_DX = 16.f;     // 文字左缘距鼠标 x
constexpr float CURSOR_READOUT_DY = 14.f;     // 首行中心距鼠标 y
constexpr float CURSOR_READOUT_LINE_H = 20.f; // 行距
constexpr unsigned CURSOR_READOUT_FONT = 16;  // 字号
inline const sf::Color CURSOR_READOUT_COLOR(0, 214, 255, 235); // 青色（同草图）

// ── 颜色 ──
inline const sf::Color TEXT_NORMAL(255, 255, 255, 255);
inline const sf::Color TEXT_WARN(255, 200, 50, 255);
inline const sf::Color TEXT_DANGER(255, 80, 80, 255);
inline const sf::Color TEXT_OK(80, 255, 120, 255);

} // namespace HUDLayout

// ============================================================
// MinimapLayout — 正下方（水平居中、贴下缘）的圆形小地图
// ============================================================
// ★ 形态：圆形、【正下方】、【我方恒在圆心】。
//   映射 = 以玩家为原点 + 量程随主视图缩放（RANGE_BASE_M × zoom）：
//     屏幕偏移 = (实体世界坐标 − 玩家世界坐标) × (R / 实际量程)
//   超出量程的敌人**贴到圆缘**而不是消失 —— 保留"威胁在哪个方位"这个信息。
// ★ 已去掉 "1 km" 比例尺（按指示）：量程只存在于代码里，不再画到屏幕上。
// ★ 左右两侧留给 StatusBarLayout 的两条竖直状况条（节流阀 / 反应堆）。
namespace MinimapLayout {

constexpr float R = 110.f;              // 圆半径（像素）
constexpr float BOTTOM_MARGIN = 20.f;   // 圆【下缘】距窗口下缘（水平居中于窗口）
// 小地图量程 = 主视图【可见范围】的倍数（按指示：小地图要始终比视野大很多）。
// ★ 不是固定值：量程 = 主视图可见半对角线 × 本系数，故滚轮缩放时小地图同步变化，
//   且"小地图 / 视野"的比例关系恒定 —— 永远大很多，不会在缩小时被视野追上。
//   要更远/更近就改这一个数（5 = 视野半径的 5 倍，即面积的 25 倍）。
constexpr float MINIMAP_RANGE_FACTOR = 5.f;

// ── 比例尺（按指示：在小地图上显示当前比例）──
// ★ 量程是动态的，故标签必须【每帧按当前量程生成】，不能写死。
//   横线长取 = R（= 一个量程），使"线长 ↔ 数字"自洽：线有多长，就代表多远。
// ★ 画在【圆的上方】而不是圆内：圆内要留给战术信息，且量程会变、数字长短会跳。
constexpr float SCALE_DY = 12.f;        // 横线中心距圆顶（上方）
constexpr float SCALE_TEXT_DY = 11.f;   // 文字中心距横线（在横线再上方）
constexpr float SCALE_CAP_H = 5.f;      // 两端端帽高
constexpr float SCALE_THICK = 1.f;      // 横线/端帽线宽
constexpr unsigned SCALE_FONT = 14;     // 比例数字字号
inline const sf::Color SCALE_TEXT(200, 210, 225, 170);  // 比例尺（横线 + 文字同色）

constexpr float TRI_LEN = 13.f;         // 敌方三角高（★ 放大：只有敌方舰船可被选中，画大好点）
constexpr float TRI_HALF_W = 6.5f;      // 敌方三角底边半宽
constexpr float SELF_LEN = 12.f;        // 己方三角略大，便于一眼定位
constexpr float SELF_HALF_W = 6.f;
constexpr float EDGE_PAD = 6.f;         // 贴边时的内缩，避免三角压住圆缘
constexpr float BORDER_THICK = 1.f;     // 圆缘线宽

// 小地图【点选】（按指示：只支持选中敌方舰船）
// ★ 拾取半径比三角再大一圈：这是"点一下就要中"的操作，容错比精确更重要。
constexpr float PICK_R = 18.f;          // 命中半径（像素，以标记中心为圆心）

// 已选目标的属性/详情面板（按指示：选中后显示）
constexpr unsigned INFO_FONT = 15;      // 字号
constexpr float    INFO_LINE_H = 18.f;  // 行距
inline const sf::Color INFO_TEXT(200, 210, 225, 220);    // 正文
inline const sf::Color INFO_ACCENT(120, 200, 255, 255);  // 标题（同"选中"色）

// ── 弹药标记（按指示：炮弹=小圆点、导弹=小长方形）──
// ★ 三级大小必须分得开，按【面积】核对（三角已放大到 13×13）：
//     炮弹点 π·1.5² ≈ 7.1 px²  <  导弹 5×3 = 15 px²  ≪  敌舰三角 ½·13·13 ≈ 84.5 px²
//   改其中任何一级尺寸时，都要回头重新核这个关系（导弹要"远小于三角、但大于炮弹"）。
// ★ 归属用【颜色】区分（同己方绿 / 敌方红），类型用【形状】区分 —— 与舰船三角同一套配色。
constexpr float BULLET_DOT_R = 1.5f;    // 炮弹点半径（面积 ≈7.1px²，满足"至少 5px"）
constexpr float MISSILE_RECT_W = 5.f;   // 导弹长方形宽
constexpr float MISSILE_RECT_H = 3.f;   // 导弹长方形高（面积 = 15px²）

// ── 敌方相对速度矢量（表示"相对速度 + 相对方向"）──
// ★ 长度 = |v敌 − v己| × VEL_LOOKAHEAD_S，且【与位置共用同一套 px/m】—— 于是这根线
//   的含义是"照当前相对速度再飞 VEL_LOOKAHEAD_S 秒，敌我相对位移就有这么长"：
//   长度读作相对速度、指向读作相对方向。线指向圆心 ⇒ 正在接近。
//   ★ T=1 s 的取值理由：圆量程 1000m，一条 300 m/s 的相对速度 → 约 33px（半径的 30%），
//     正好"一眼看得出快慢"又不会顶到圆缘。
// ★ 但纯线性有个坑（实测踩到）：本关敌我相对速度只有约 6 m/s → 长度 0.6px → 整根消失。
//   故加【最小绘制长度】兜底：相对速度超过死区就至少画这么长，方向永远可读；
//   代价是慢速段只能读方向、读不出快慢（已在下面注明）。
// ★ 线会被裁到圆内（射线-圆相交），故不会插出小地图去压住两侧的状况条。
constexpr float VEL_LOOKAHEAD_S = 1.f;    // 相对速度矢量的提前量（秒）
constexpr float VEL_DEADZONE_MPS = 2.f;   // 相对速度低于此值视为"基本静止"，不画
constexpr float VEL_MIN_DRAW_PX = 14.f;   // 最小绘制长度：必须【明显大于】箭头长，否则6px 的杆
                                          // 会被 7px 的箭头整个盖住，只剩一个箭头看不出方向
constexpr float VEL_HEAD_LEN = 7.f;       // 箭头长
constexpr float VEL_HEAD_HALF_W = 3.f;    // 箭头底边半宽
constexpr float VEL_LINE_THICK = 1.5f;    // 线宽

inline const sf::Color BORDER(200, 210, 225, 90);       // 圆缘
inline const sf::Color SELF_COLOR(120, 255, 160, 235);  // 己方（绿）
inline const sf::Color ENEMY_COLOR(255, 90, 90, 235);   // 敌方（红）
inline const sf::Color VEL_COLOR(255, 190, 90, 220);    // 相对速度矢量（琥珀）

} // namespace MinimapLayout

// ============================================================
// StatusBarLayout — 小地图两侧的两条【竖直】状况条（节流阀 / 反应堆）
// ============================================================
// ★ 贴在 MinimapLayout 那个圆的左右两侧：左 = 节流阀，右 = 反应堆。
//   条高取"圆的直径减去上下内缩"，使条 / 圆 / 条 视觉上成为一组仪表，
//   且随窗口尺寸一起走（位置由 GameUI::layoutGauges 依 MinimapLayout 算）。
// ★ 填充自底部往上长。
// ★ 条【下】没有空间（贴近窗口下缘），故标签放在条【顶】上方。
namespace StatusBarLayout {

constexpr float W = 14.f;               // 条宽
constexpr float GAP = 20.f;             // 条与圆缘的水平间距（同时留给标签横向溢出）
constexpr float TOP_INSET = 6.f;        // 条顶低于圆顶（条比圆略短，像仪表）
constexpr float BOTTOM_INSET = 6.f;     // 条底高于圆底
constexpr unsigned LABEL_FONT = 13;     // 标签字号
constexpr float LABEL_CENTER_DY = 18.f; // 标签中心距条顶（在条上方）

// 反应堆条的量：反应堆【温度】，上界 40 keV。
// ★ 40 是与左侧栏 TEMP 条（ReactorParamsInstrument 的 m_kevSlider: 0..40）对齐的取值；
//   若要统一，应把这个上界提到一处共享常量，而不是两处各写一遍。
constexpr float REACTOR_TEMP_MAX_KEV = 40.f;

inline const sf::Color BAR_BG(200, 210, 225, 40);           // 条衬底
inline const sf::Color BAR_FILL_THROTTLE(120, 255, 160, 210); // 节流阀填充（绿，同己方）
inline const sf::Color BAR_FILL_REACTOR(255, 170, 80, 210);   // 反应堆填充（琥珀，表温度）
inline const sf::Color LABEL(200, 210, 225, 200);           // 标签文字

} // namespace StatusBarLayout

// ============================================================
// ShipStatusLayout — 左下角：放大的己舰 + 右侧逐模块状态
// ============================================================
// ★ 布局：左 = 把玩家舰船【放大】画在一块正方形里（复用 ShipEntity::draw 与
//   ArmorSystem 已有的损伤着色，不新造渲染路径）；右 = 逐模块 色块 + 名称 + 状态。
// ★ 位置选左下角：左栏 4 个表单在上方、两条竖直状况条与迷你地图在正中，此处是空的。
namespace ShipStatusLayout {

constexpr float MARGIN_X = 12.f;        // 面板距窗口左缘
constexpr float MARGIN_Y = 12.f;        // 面板距窗口下缘
constexpr float SHIP_BOX = 170.f;       // 放大舰船所在正方形边长
constexpr float GAP = 12.f;             // 舰船框与右侧文字列的间距
constexpr float ROW_H = 17.f;           // 每个模块一行的高度
constexpr unsigned FONT = 14;           // 字号
constexpr float SWATCH = 8.f;           // 状态色块边长
constexpr float SWATCH_GAP = 6.f;       // 色块与名称间距
constexpr float STATUS_DX = 104.f;      // 状态词相对名称左缘的偏移（按列对齐）
// 放大倍数 = 1/SHIP_BOX_MARGIN：包围盒最长边 × 本值 = 视口边长（1.35 = 四周留 35% 余量）
constexpr float SHIP_BOX_MARGIN = 1.35f;
constexpr float FRAME_THICK = 1.f;

// ── 损伤五档配色 ──
// ★ 取 VS Code 暗夜主题里的实际色值（注释灰 / 函数黄 / 字符串橙 / 错误红），
//   比纯黄纯红柔和、不刺眼。命名只用颜色本身，不带任何产品名。
inline const sf::Color GRAY       (133, 133, 133, 255);  // 满（默认档，刻意不抢眼）
inline const sf::Color SOFT_YELLOW(220, 220, 170, 255);  // 轻度损伤
inline const sf::Color TERRACOTTA (206, 145, 120, 255);  // 中度损伤
inline const sf::Color SOFT_RED   (244,  71,  71, 255);  // 重度损伤
inline const sf::Color UNABLE     (  0,   0,   0, 255);  // 无法工作（黑；靠闪烁文字辨读）
inline const sf::Color BLINK_ON   (255, 255, 255, 255);  // 失效闪烁：白
inline const sf::Color FRAME      (200, 210, 225,  60);  // 舰船外框
inline const sf::Color TEXT       (200, 210, 225, 200);  // 模块名

// 五档阈值（按【剩余健康】= 1 − 归一化损伤 判；与指示一致）：
//   ≥0.99 满 · ≥0.70 轻度 · ≥0.40 中度 · >0 重度 · ==0 无法工作
constexpr float T_FULL   = 0.99f;
constexpr float T_LIGHT  = 0.70f;
constexpr float T_MEDIUM = 0.40f;

// 失效文字闪烁：一个周期内前半白、后半红（单位：秒）
constexpr float BLINK_PERIOD = 0.6f;

} // namespace ShipStatusLayout

// ============================================================
// ChartLayout — 左侧栏里的动态图表（时间序列折线）
// ============================================================
// ★ 数值全部是本计划的暂拟值，按 AGENT.md 应由你审定：
//   图高 56 / 每 4 帧一点 / 180 点（≈12 s @60fps） / 纵轴自动量程带下限。
namespace ChartLayout {

constexpr float W = 340.f;          // 图宽（与左侧栏同宽）
constexpr float H = 56.f;           // 图高
constexpr float PAD = 3.f;          // 内边距
constexpr int SAMPLE_EVERY = 4;     // 每 N 帧采一个点（与渲染帧率解耦）
// 每曲线点数：窗口时长 = POINTS × SAMPLE_EVERY ÷ 60fps。150 × 4 ÷ 60 = 10 s（按指示定为 10s）
constexpr std::size_t POINTS = 150;
constexpr float MIN_RANGE = 1e-3f;  // 纵轴量程下限：防数值静止时把抖动放大成噪声

inline const sf::Color FRAME(200, 210, 225, 70);   // 图框

// ── 图例（图表下方逐行：色块 + 名称 + 当前值）──
// ★ 行数 = 曲线条数，故整块高度随曲线数变 —— 这就是 contentHeight() 不能是静态量的原因。
constexpr float LEGEND_GAP = 4.f;           // 图下方到图例的间距
constexpr float LEGEND_ROW_H = 15.f;        // 行高
constexpr unsigned LEGEND_FONT = 13;        // 字号
constexpr float LEGEND_SWATCH = 7.f;        // 色块边长
constexpr float LEGEND_SWATCH_GAP = 6.f;    // 色块与名称的间距
constexpr float LEGEND_VALUE_DX = 8.f;      // 名称与当前值的间距
inline const sf::Color LEGEND_TEXT(200, 210, 225, 200);  // 名称文字

// 曲线配色（按语义取用；同一张图内避免相近色）
inline const sf::Color C_TEMP(255, 150, 90, 220);      // 温度
inline const sf::Color C_PRES(120, 200, 255, 220);     // 压强
inline const sf::Color C_PWR(160, 255, 140, 220);      // 功率
inline const sf::Color C_THRUST(255, 210, 90, 220);    // 推力
inline const sf::Color C_THROTTLE(160, 200, 255, 220); // 油门
inline const sf::Color C_AB(255, 120, 160, 220);       // 加力
inline const sf::Color C_FLOW(140, 230, 230, 220);     // 质量流率
inline const sf::Color C_SPEED(160, 255, 140, 220);    // 速度
inline const sf::Color C_ACCEL(255, 170, 90, 220);     // 加速度
inline const sf::Color C_AMMO(255, 230, 140, 220);     // 主炮弹药合计
inline const sf::Color C_MISSILE(180, 220, 255, 220);  // 导弹余量合计

} // namespace ChartLayout

// ============================================================
// 左侧栏（需求②：所有数据表单收纳到左侧，默认折叠，点标题栏展开）
// ============================================================
// 每个表单 = 一个 HudWindow（自带折叠动画/标题栏/视口裁剪）。
// GameUI 每帧按各窗口的【当前动画高度】自上而下堆叠，故折叠时后面的条目会上移。
namespace LeftColumn {

constexpr float X = 10.f;                  // 内容基区左缘（= 框左缘贴窗口左缘 0）
constexpr float W = 340.f;                 // 内容基区宽（= 图表宽度）
constexpr float GAP = 6.f;                 // 条目之间的纵向间隙
constexpr float CHART_GAP = 10.f;          // 图表与上方仪表之间的间距

// 仪表部分高度（固定值；武器表单例外：按弹药行数动态算）
constexpr float REACTOR_INSTR_H = 640.f;   // 反应堆 9 个读数（8×LEFT_READOUT_DY + 单条高）
constexpr float PROP_INSTR_H    = 190.f;   // 推进 3 个滑条（2×SLIDER_ROW_GAP + 单条高）

// 表单内容总高 = 仪表高 + 间距 + 图高
constexpr float FORM_REACTOR_H = REACTOR_INSTR_H + CHART_GAP + ChartLayout::H;
constexpr float FORM_PROP_H    = PROP_INSTR_H + CHART_GAP + ChartLayout::H;

} // namespace LeftColumn
