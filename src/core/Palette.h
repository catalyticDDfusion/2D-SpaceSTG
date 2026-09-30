#pragma once
#include <SFML/Graphics.hpp>
#include <cstdint>

// ============================================================
// Palette — 游戏内 UI 配色的【唯一真源】
// ============================================================
// ★ 只放【色值】，语义命名（阵营 / 状态 / 中性 / 文本 / 仪表盘 / 图表），
//   不按页面命名。页面专属的 layout 头里那些名字保留为别名（= Palette::X），
//   调用点零改动。
// ★ 依赖方向：本文件在 core（最底层），world 与 ui 都能 include。
// ★ 验收：把本文件的值全改成【同一个颜色】→ 游戏内 UI（含所有文字色）应整体变色；
//   若还有哪块没变，说明那里仍写着字面量，没接进来。
// ============================================================
namespace Palette {

// 同色、换 alpha（半透明变体：条填充 / 弧 / 描边等）
inline sf::Color alpha(const sf::Color& c, std::uint8_t a) {
    return sf::Color(c.r, c.g, c.b, a);
}

// ── Alpha 四阶制（UI 唯一分层）──────────────────────────────
// ★ 明度管主次（见下方底色阶梯），alpha 只表达"这一层叠在世界上的融合/遮挡程度"。
//   游戏内 UI 不要再写别的 alpha 数字，一律引这四档。
//   例外：0 = 完全透明（开关，非层级）；不调用 alpha() = 不透明（255）。
constexpr std::uint8_t A_SURFACE = 60;   // 背景级：衬底 / 底盘 / 大面积色块
constexpr std::uint8_t A_TRACE   = 120;  // 浅色：  刻度 / 辅助线 / 框 / 未激活
constexpr std::uint8_t A_LABEL   = 180;  // 中等：  常规文字 / 数值 / 条填充
constexpr std::uint8_t A_EMPH    = 255;  // 强调：  主要文字 / 激活 / 悬停 / 标记

// ── 三原色（默认色板）：下面的语义色一律映射到这三个，配色只需改这里 ──
inline const sf::Color BLUE (96, 108, 224);
inline const sf::Color GREEN(72, 216, 96);
inline const sf::Color RED  (255, 0,  0);

// ★★★ 当前 = 验收态：所有语义色暂时全指向 BLUE。★★★
//   看到哪块不是这个蓝的，那里就没接进 Palette。

// ── 阵营（世界与 UI 共用的最基础色）──
inline const sf::Color PLAYER_BLUE = BLUE;    // 我方 / 选中 / 激活 / 强调
inline const sf::Color ENEMY_RED = BLUE;      // 敌舰
inline const sf::Color ALLY_MISSILE = BLUE;   // 我方导弹
inline const sf::Color ENEMY_MISSILE = BLUE;  // 敌方导弹（基色）
inline const sf::Color WRECK = BLUE;          // 残骸 / 中立
inline const sf::Color LEVEL_TARGET = BLUE;   // 关卡目标空域
inline const sf::Color GROUP_BOX = BLUE;      // 导弹分组框（中性色）
inline const sf::Color LOCK_MARKER = BLUE;    // 右键锁定标记（倒三角）

// ── 威胁处置（★ 临时任务配色，未来随 ThreatMark 一起重写）──
inline const sf::Color THREAT_TRACKED = BLUE;          // 橙：仅在威胁名单
inline const sf::Color THREAT_CIWS_CANDIDATE = BLUE;   // 紫：近防炮候选
inline const sf::Color THREAT_INTERCEPTED = BLUE;      // 青：已派拦截弹
inline const sf::Color THREAT_CIWS_TARGET = BLUE;      // 品红：近防炮当前目标

// ── 状态 ──
inline const sf::Color OK = BLUE;
inline const sf::Color DANGER = BLUE;
inline const sf::Color MODE_AUTO = BLUE;   // 弹种模式按钮"自动"

// ── 中性 / 文本（按明度从高到低）──
inline const sf::Color WHITE = BLUE;
inline const sf::Color TITLE_GRAY = BLUE;
inline const sf::Color LIGHT_BLUE_GRAY = BLUE;
inline const sf::Color ITEM_BLUE_GRAY = BLUE;
inline const sf::Color MUTED_BLUE_GRAY = BLUE;
inline const sf::Color DIM_BLUE_GRAY = BLUE;
inline const sf::Color BORDER_BLUE_GRAY = BLUE;
inline const sf::Color GRAY = BLUE;

// ── 面板 / 控件底 ──
inline const sf::Color DARK_BASE = BLUE;
inline const sf::Color INPUT_FILL = BLUE;
inline const sf::Color BTN_IDLE = BLUE;
inline const sf::Color BTN_HOVER = BLUE;
inline const sf::Color BTN_PRESSED = BLUE;

// ── 遮罩 ──
inline const sf::Color DIM = BLUE;   // 菜单背景压暗（alpha 由使用点定）

// ── 屏幕下方一组（仪表 + 武器）：小地图 / 读数 / 竖滑条 / 武器条 ──
//   ★ 整块换色【只改这一行】（= BLUE / GREEN / RED）；layout 只负责套 alpha 档。
inline const sf::Color INSTRUMENT = GREEN;
inline const sf::Color CRT_GREEN  = INSTRUMENT;   // 小地图仪表盘（圆底 / 圆缘 / 比例环 / 数值）

// ── 图表系列（反应堆遥测：DD / DT / D3He）──
inline const sf::Color CHART_DD = BLUE;
inline const sf::Color CHART_DT = BLUE;
inline const sf::Color CHART_D3HE = BLUE;

} // namespace Palette
