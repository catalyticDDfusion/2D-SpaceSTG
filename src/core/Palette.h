#pragma once
#include <SFML/Graphics.hpp>
#include <cstdint>

// ============================================================
// Palette — 游戏内 UI 配色的【唯一真源】
// ============================================================
// ★ 设计语言（2026-10 重做）：单色纸白 + 单一信号红。
//   - 所有中性文字 / 线框 / 仪表 = 纸白（PAPER），靠四档 alpha 分主次；
//   - 唯一的彩色是信号红（RED），只给敌方 / 危险 / 失效；
//   - 深色底（DARK_BASE / INPUT_FILL / DIM）是真正的近黑，不再跟随主色。
// ★ 语义命名（阵营 / 状态 / 中性 / 文本 / 仪表盘 / 图表），不按页面命名。
//   页面专属的 layout 头里那些名字保留为别名（= Palette::X），调用点零改动。
// ★ 依赖方向：本文件在 core（最底层），world 与 ui 都能 include。
// ★ 运行期可写：启动引导（GameSettings.cpp 里的 ColorBootstrap）读完
//   data/settings.txt 后覆盖 BLUE/GREEN/RED 与四档 alpha。
// ============================================================
namespace Palette {

// 同色、换 alpha（半透明变体：条填充 / 弧 / 描边等）
inline sf::Color alpha(const sf::Color& c, std::uint8_t a) {
    return sf::Color(c.r, c.g, c.b, a);
}

// ── Alpha 四阶制（UI 唯一分层）──────────────────────────────
// 明度管主次，alpha 只管“这一层叠在世界上的融合/遮挡程度”。
//   例外：0 = 完全透明（开关，非层级）；不调用 alpha() = 不透明（255）。
inline std::uint8_t A_SURFACE = 26;   // 背景级：衬底 / 底盘 / 大面积色块
inline std::uint8_t A_TRACE   = 66;   // 浅色：  刻度 / 辅助线 / 框 / 未激活
inline std::uint8_t A_LABEL   = 148;  // 中等：  常规文字 / 数值 / 条填充
inline std::uint8_t A_EMPH    = 238;  // 强调：  主要文字 / 激活 / 悬停 / 标记

// ── 主色（纸白 / 仪表白 / 信号红）：下面的语义色一律映射到这三个 ──
inline sf::Color BLUE (237, 239, 242);   // 纸白：UI 主 ink
inline sf::Color GREEN(237, 239, 242);   // 仪表白：与主色同一纸白（单色体系）
inline sf::Color RED  (255,  90,  78);   // 信号红：敌方 / 危险 / 失效

// 把 GameSettings 里的配色写入本调色板（定义在 GameSettings.cpp）。
// ★ 只在启动时调一次；调用后【派生色不会自动跟】——必须在各 layout 的
//   静态初始化之前调用（见 ColorBootstrap 的 init_priority）。
void applyUiColors();

// ── 阵营（世界与 UI 共用的最基础色）──
inline const sf::Color PLAYER_BLUE = BLUE;    // 我方 / 选中 / 激活 / 强调
inline const sf::Color ENEMY_RED = RED;       // 敌舰
inline const sf::Color ALLY_MISSILE = BLUE;   // 我方导弹
inline const sf::Color ENEMY_MISSILE = RED;   // 敌方导弹（基色）
inline const sf::Color WRECK(196, 199, 205);  // 残骸 / 中立：比纸白低一档的冷灰
inline const sf::Color LEVEL_TARGET = BLUE;   // 关卡目标空域
inline const sf::Color GROUP_BOX = RED;       // 导弹分组框（敌方反舰弹）
inline const sf::Color LOCK_MARKER = RED;     // 锁定目标标记（静态倒三角▼）

// ── 威胁处置 ──
//   四档全取敌红：它们就是敌导弹 aimbox 的四个状态色。
inline const sf::Color THREAT_TRACKED = RED;          // 仅在威胁名单
inline const sf::Color THREAT_CIWS_CANDIDATE = RED;   // 近防炮候选
inline const sf::Color THREAT_INTERCEPTED = RED;      // 已派拦截弹
inline const sf::Color THREAT_CIWS_TARGET = RED;      // 近防炮当前目标

// ── 状态 ──
inline const sf::Color OK = BLUE;
inline const sf::Color DANGER = RED;        // 警示（损坏模块播报 / 弹种"关闭"按钮）
inline const sf::Color MODE_AUTO = BLUE;    // 弹种模式按钮"自动"

// ── 中性 / 文本（统一纸白；层次由调用点的 alpha 决定）──
inline const sf::Color WHITE = BLUE;
inline const sf::Color TITLE_GRAY = BLUE;
inline const sf::Color LIGHT_BLUE_GRAY = BLUE;
inline const sf::Color ITEM_BLUE_GRAY = BLUE;
inline const sf::Color MUTED_BLUE_GRAY = BLUE;
inline const sf::Color DIM_BLUE_GRAY = BLUE;
inline const sf::Color BORDER_BLUE_GRAY = BLUE;
inline const sf::Color GRAY(74, 77, 83);

// ── 面板 / 控件底（真正的中性深色，不跟随主色）──
inline const sf::Color DARK_BASE(8, 9, 11);      // 菜单/面板近黑底
inline const sf::Color INPUT_FILL(14, 15, 18);   // 输入框填充
inline const sf::Color BTN_IDLE(24, 26, 30);     // 按钮常态底
inline const sf::Color BTN_HOVER = BLUE;         // 按钮悬停：纸白反白
inline const sf::Color BTN_PRESSED(198, 201, 207);// 按钮按下：稍暗的纸白

// ── 遮罩 ──
inline const sf::Color DIM(0, 0, 0);   // 菜单背景压暗（alpha 由使用点定）

// ── 屏幕下方一组（仪表 + 武器）：小地图 / 读数 / 竖滑条 / 武器条 ──
inline const sf::Color INSTRUMENT = GREEN;
inline const sf::Color CRT_GREEN  = INSTRUMENT;   // 小地图仪表盘

// ── 图表系列（反应堆聚变贡献比例：DD / DT / D3He）──
//   单色体系：用三档明度而不是三种色相（三档都要在近黑底上看得见）。
inline const sf::Color CHART_DD(237, 239, 242);
inline const sf::Color CHART_DT(170, 174, 180);
inline const sf::Color CHART_D3HE(104, 108, 115);

} // namespace Palette
