#pragma once
#include <SFML/Graphics.hpp>
#include <cstdint>

// ============================================================
// TelegraphLayout — 反应堆车钟（Engine Order Telegraph）布局 / 手感常量
// ============================================================
// 圆心固定在窗口右上角，扇弧向左下展开，5 档均分。
// 角度定义（SFML 角度：0°=右，90°=下，180°=左；y 轴向下）：
//   起始 90°（正下）→ 扫 90° → 结束 180°（正左）。
// 档位从正下到正左依次：DEPRESS → FLANK → IDLE → STARTUP → SHUTDOWN。
//
// ★ 显示形态：档位名【不再画文字】，改为每档一枚朝圆心的箭头（ARROW_*）；
//   当前档位在弧带内侧的固定位置用中文显示（STATUS_*）；
//   "当前在哪一档"由对应扇弧高亮表示。
// ★ 档位的英文匹配键不在本文件 —— 见 ReactorTelegraph.cpp 的 kSlots。
//   本文件只管几何与配色。
// ============================================================
namespace TelegraphLayout {

// ── 扇弧透明度（与信息窗 HUD_WINDOW_ALPHA 已拆开，独立控制）──
constexpr std::uint8_t TELEGRAPH_ARC_ALPHA = 20;

// ── 几何 ──
// ★ 弧带（那圈淡色）半径再次缩小：外缘 294→206、内缘 84→92（带更薄、更靠内）。
// ★ 箭头半径【保持 134 不变】—— 你说箭头的位置已经合适，故这次只收弧带，
//   不跟着动箭头（ARROW_RADIUS_IN_OFFSET 50→42 正是为了抵掉内缘外移的 8）。
constexpr float RADIUS_OUT = 206.f; // 外缘半径
constexpr float RING_THICK = 114.f; // 环带径向厚度
constexpr float RADIUS_IN = RADIUS_OUT - RING_THICK; // 内缘半径 = 92
// 档位箭头所在半径：贴着内缘往外一点 = 134（与缩弧带之前一致）
constexpr float ARROW_RADIUS_IN_OFFSET = 42.f;
constexpr float RADIUS_MID = RADIUS_IN + ARROW_RADIUS_IN_OFFSET;

constexpr float ANGLE_START = 90.f;                  // 起始角（正下方）
constexpr float ANGLE_SWEEP = 90.f;                  // 张角（扫到正左）
constexpr int SLOT_COUNT = 5;                        // 档位数
constexpr float SLOT_DEG = ANGLE_SWEEP / SLOT_COUNT; // 每档角宽 = 18°
constexpr float GAP_DEG = 1.5f; // 相邻扇弧之间的角度间隙

// ── 档位箭头（细等腰三角，尖朝圆心；取代原档位文字）──
constexpr float ARROW_LEN = 15.f;    // 三角高（径向）
constexpr float ARROW_HALF_W = 5.f;  // 底边半宽

// ── 当前档位中文读数（固定位置，不随档位移动）──
// ★ 按指示【再往右上角挪一些】：改成绝对值 75（不再挂在 RADIUS_IN 上 ——
//   弧带缩过一次，跟着内缘走会让读数反而往外飘）。其余组件的位置一律未动。
constexpr float STATUS_RADIUS = 75.f;                             // 距圆心半径
constexpr float STATUS_ANGLE = ANGLE_START + ANGLE_SWEEP * 0.5f;  // 扇弧中张角 = 135°
constexpr unsigned STATUS_FONT = 20;                              // 中文读数字号

// ── 配色（扇弧 alpha 独立，见 TELEGRAPH_ARC_ALPHA）──
inline const sf::Color ARC_IDLE(128, 128, 128,
                                TELEGRAPH_ARC_ALPHA); // 未激活扇弧
inline const sf::Color ARC_ACTIVE(120, 200, 255,
                                  TELEGRAPH_ARC_ALPHA); // 当前档位扇弧
inline const sf::Color ARROW_IDLE(200, 210, 225, 170);   // 未激活档位箭头
inline const sf::Color ARROW_ACTIVE(120, 200, 255, 255); // 当前档位箭头
inline const sf::Color STATUS_TEXT(200, 210, 225, 255);  // 当前档位中文读数

} // namespace TelegraphLayout
