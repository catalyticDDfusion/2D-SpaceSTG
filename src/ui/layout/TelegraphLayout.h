#pragma once
#include <SFML/Graphics.hpp>
#include <cstdint>

// ============================================================
// TelegraphLayout — 反应堆车钟（Engine Order Telegraph）布局 / 手感常量
// ============================================================
// 圆心固定在窗口右上角，扇弧向左下展开，5 档均分。
// 角度定义（SFML 角度：0°=右，90°=下，180°=左；y 轴向下）：
//   起始 90°（正下）→ 扫 90° → 结束 180°（正左）。
// 档位从正下到正左依次：DEPRESS → COMBAT → STANDBY → STARTUP → SHUTDOWN。
// ============================================================
namespace TelegraphLayout {

// ── 扇弧透明度（与信息窗 HUD_WINDOW_ALPHA 已拆开，独立控制）──
constexpr std::uint8_t TELEGRAPH_ARC_ALPHA = 20;

// ── 几何 ──
constexpr float RADIUS_OUT = 420.f; // 外缘半径（游标所在）
constexpr float RING_THICK = 300.f; // 环带径向厚度（≈外缘，内部只剩极小镂空）
constexpr float RADIUS_IN = RADIUS_OUT - RING_THICK; // 内缘半径 = 40
constexpr float RADIUS_MID =
    (RADIUS_IN + RADIUS_OUT) * 0.5f; // 档位文字半径 = 230

constexpr float ANGLE_START = 90.f;                  // 起始角（正下方）
constexpr float ANGLE_SWEEP = 90.f;                  // 张角（扫到正左）
constexpr int SLOT_COUNT = 5;                        // 档位数
constexpr float SLOT_DEG = ANGLE_SWEEP / SLOT_COUNT; // 每档角宽 = 18°
constexpr float GAP_DEG = 1.5f; // 相邻扇弧之间的角度间隙（不紧密排列）

// ── 游标（细等腰三角，尖朝圆心）──
constexpr float CURSOR_LEN = 26.f;   // 三角高（径向）
constexpr float CURSOR_HALF_W = 7.f; // 底边半宽
constexpr float SPRING_K = 220.f;    // 游标吸附弹簧刚度
constexpr float DAMP_C = 20.f;       // 游标阻尼（越小回弹越明显）

// ── 文字 ──
constexpr unsigned ITEM_FONT = 18; // 档位名字号

// ── 配色（扇弧 alpha 独立，见 TELEGRAPH_ARC_ALPHA）──
inline const sf::Color ARC_IDLE(128, 128, 128,
                                TELEGRAPH_ARC_ALPHA); // 未激活扇弧
inline const sf::Color ARC_ACTIVE(120, 200, 255,
                                  TELEGRAPH_ARC_ALPHA); // 当前档位扇弧
inline const sf::Color TEXT_IDLE(200, 210, 225, 170);          // 未激活档位名
inline const sf::Color TEXT_ACTIVE(200, 210, 225, 255);        // 当前档位名
inline const sf::Color CURSOR(255, 220, 120, 255);             // 游标

} // namespace TelegraphLayout
