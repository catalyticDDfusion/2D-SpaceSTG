#pragma once
#include <SFML/Graphics.hpp>
#include <cstdint>
#include "CommonLayout.h"   // 跨页共用色（PLAYER_BLUE）

// ============================================================
// TelegraphLayout — 反应堆车钟（Engine Order Telegraph）布局 / 手感常量
// ============================================================
// 圆心固定在窗口右上角，扇弧向左下展开，4 档均分。
// 角度定义（SFML 角度：0°=右，90°=下，180°=左；y 轴向下）：
//   起始 90°（正下）→ 扫 90° → 结束 180°（正左）。
// 档位从正下到正左依次：FLANK → IDLE → STARTUP → SHUTDOWN。
// ============================================================
namespace TelegraphLayout {

// ── 扇弧透明度（走四阶的背景级；与信息窗 HUD_WINDOW_ALPHA 相互独立）──
// ★ 运行期可写（Palette::A_* 会由启动引导覆盖）⇒ 不能是 constexpr
inline const std::uint8_t TELEGRAPH_ARC_ALPHA = Palette::A_SURFACE;

// ── 几何（整体 0.8×：只动这两个半径，字号/游标尺寸不动）──
constexpr float RADIUS_OUT = 336.f; // 外缘半径（游标所在）
constexpr float RING_THICK = 240.f; // 环带径向厚度
constexpr float RADIUS_IN = RADIUS_OUT - RING_THICK; // 内缘半径 = 96
constexpr float RADIUS_MID =
    (RADIUS_IN + RADIUS_OUT) * 0.5f; // 档位文字半径 = 216

constexpr float ANGLE_START = 90.f;                  // 起始角（正下方）
constexpr float ANGLE_SWEEP = 90.f;                  // 张角（扫到正左）
constexpr int SLOT_COUNT = 4;                        // 档位数
constexpr float SLOT_DEG = ANGLE_SWEEP / SLOT_COUNT; // 每档角宽 = 22.5°
constexpr float GAP_DEG = 1.5f; // 相邻扇弧之间的角度间隙（不紧密排列）

// ── 游标（细等腰三角，尖朝圆心）──
constexpr float CURSOR_LEN = 26.f;   // 三角高（径向）
constexpr float CURSOR_HALF_W = 7.f; // 底边半宽
constexpr float CURSOR_SEP = 8.f;    // 内外两枚游标的径向间距（外=目标、内=实际）
constexpr float SPRING_K = 220.f;    // 游标吸附弹簧刚度
constexpr float DAMP_C = 20.f;       // 游标阻尼（越小回弹越明显）

// ── 文字 ──
constexpr unsigned ITEM_FONT = 18; // 档位名字号

// ── 配色（扇弧 alpha 独立，见 TELEGRAPH_ARC_ALPHA）──
inline const sf::Color ARC_IDLE    = Palette::alpha(Palette::GRAY, TELEGRAPH_ARC_ALPHA); // 未激活扇弧
inline const sf::Color ARC_ACTIVE  = Palette::alpha(Palette::PLAYER_BLUE, TELEGRAPH_ARC_ALPHA); // 当前档位扇弧
inline const sf::Color TEXT_IDLE   = Palette::alpha(Palette::LIGHT_BLUE_GRAY, Palette::A_LABEL); // 未激活档位名
inline const sf::Color TEXT_ACTIVE = Palette::LIGHT_BLUE_GRAY;                      // 当前档位名
// 游标（白）：内箭一档 alpha、外箭二档 alpha（四阶阶梯见 Palette::A_*）
inline const sf::Color CURSOR_INNER = Palette::alpha(Palette::WHITE, Palette::A_SURFACE);
inline const sf::Color CURSOR_OUTER = Palette::alpha(Palette::WHITE, Palette::A_TRACE);

} // namespace TelegraphLayout
