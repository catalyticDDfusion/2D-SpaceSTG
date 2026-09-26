#include "ReactorTelegraph.h"
#include "UiMath.h"           // ui::dirDeg
#include "core/Constants.h"   // Const::PI
#include "layout/TelegraphLayout.h"
#include <algorithm>
#include <cmath>
#include <cstring>

using namespace TelegraphLayout;

namespace {

// 档位表：顺序 = 从正下(90°)到正左(180°)，与 TelegraphLayout 注释一致。
//   key     —— 【英文】与遥测 reactorMode 做 strcmp 的匹配键（sim 层不本地化）
//   labelZh —— 【中文】仅用于显示当前档位
struct SlotDef {
    const char*   key;
    const char*   labelZh;
    UICommandType cmd;
};
const SlotDef kSlots[SLOT_COUNT] = {
    {"DEPRESS",  "泄压", UICommandType::ReactorDepress},
    {"FLANK",    "加力", UICommandType::ReactorCombat},    // 油门 Z/X 可调的全功率档
    {"IDLE",     "怠速", UICommandType::ReactorStandby},   // 固定 10 MPa 低功率稳态
    {"STARTUP",  "启动", UICommandType::ReactorStartup},
    {"SHUTDOWN", "停堆", UICommandType::ReactorShutdown},
};

// 档位 i 的中心角
float slotCenterDeg(int i) {
    return ANGLE_START + (static_cast<float>(i) + 0.5f) * SLOT_DEG;
}

// ── Ctrl+数字 的快捷键 → kSlots 下标 ──
// ★ 只挑最常用的三档：Ctrl+1 停堆 / Ctrl+2 怠速 / Ctrl+3 加力。
//   车钟共 5 档，键盘不铺 5 个键；启动与泄压仍走"点击扇弧"。
//   （要改映射或扩到 Ctrl+1..5，只动这一张表。）
constexpr int kHotkeyToSlot[3] = {4 /*SHUTDOWN 停堆*/, 2 /*IDLE 怠速*/, 1 /*FLANK 加力*/};

} // namespace

ReactorTelegraphControl::ReactorTelegraphControl()
{
    m_text.setCharacterSize(STATUS_FONT);
    m_text.setColor(STATUS_TEXT);
}

// ============================================================
// 数据绑定
// ============================================================

void ReactorTelegraphControl::bind(const TelemetrySnapshot& snap) {
    if (!snap.reactorMode) return;
    for (int i = 0; i < SLOT_COUNT; ++i) {
        if (std::strcmp(snap.reactorMode, kSlots[i].key) == 0) {
            m_slot = i;
            return;
        }
    }
}

// ============================================================
// 几何 / 交互
// ============================================================

int ReactorTelegraphControl::slotAtPixel(const sf::Vector2f& pixel) const {
    const sf::Vector2f rel = pixel - m_pivot;
    const float r = std::hypot(rel.x, rel.y);
    if (r < RADIUS_IN || r > RADIUS_OUT) return -1;

    float deg = std::atan2(rel.y, rel.x) * 180.f / Const::PI;
    if (deg < 0.f) deg += 360.f;
    if (deg < ANGLE_START || deg > ANGLE_START + ANGLE_SWEEP) return -1;

    int slot = static_cast<int>((deg - ANGLE_START) / SLOT_DEG);
    slot = std::clamp(slot, 0, SLOT_COUNT - 1);
    return slot;
}

bool ReactorTelegraphControl::capturesPixel(const sf::Vector2i& pixel) const {
    // 直接复用点击用的那套命中（扇弧内外缘 + 张角），保证"拦的位置"与"能点的位置"永远一致
    return slotAtPixel(sf::Vector2f(static_cast<float>(pixel.x),
                                    static_cast<float>(pixel.y))) >= 0;
}

void ReactorTelegraphControl::handleEvent(const sf::Event& event,
                                          const sf::RenderWindow& window,
                                          CommandQueue& cmdQueue) {
    (void)window;

    // ── Ctrl+1/2/3 → 常用三档（停堆 / 怠速 / 加力）──
    // ★ 与"点击扇弧"走完全相同的路径（push kSlots[slot].cmd），
    //   故档位合法性、执行层语义都不用另写一套，也就不会两处走偏。
    if (const auto* kp = event.getIf<sf::Event::KeyPressed>()) {
        if (!kp->control) return;
        using K = sf::Keyboard::Key;
        int idx = -1;
        if      (kp->code == K::Num1) idx = 0;
        else if (kp->code == K::Num2) idx = 1;
        else if (kp->code == K::Num3) idx = 2;
        if (idx < 0) return;
        cmdQueue.push(kSlots[kHotkeyToSlot[idx]].cmd);
        return;
    }

    if (const auto* mb = event.getIf<sf::Event::MouseButtonPressed>()) {
        if (mb->button != sf::Mouse::Button::Left) return;
        const sf::Vector2f p(static_cast<float>(mb->position.x),
                             static_cast<float>(mb->position.y));
        const int slot = slotAtPixel(p);
        if (slot >= 0) cmdQueue.push(kSlots[slot].cmd);
    }
}

void ReactorTelegraphControl::layoutForWindow(const sf::RenderWindow& window) {
    m_pivot = sf::Vector2f(static_cast<float>(window.getSize().x), 0.f);
}

// ============================================================
// 渲染
// ============================================================

void ReactorTelegraphControl::drawArc(sf::RenderWindow& window, int slot,
                                      bool active) const {
    // 两侧各收 GAP_DEG/2，使相邻扇弧之间留缝（不紧密排列）
    const float a0 = ANGLE_START + static_cast<float>(slot) * SLOT_DEG + GAP_DEG * 0.5f;
    const float a1 = a0 + SLOT_DEG - GAP_DEG;
    const sf::Color col = active ? ARC_ACTIVE : ARC_IDLE;

    constexpr int SEG = 24;   // 每段弧细分（越大越圆）
    sf::VertexArray band(sf::PrimitiveType::TriangleStrip);
    for (int k = 0; k <= SEG; ++k) {
        const float a = a0 + (a1 - a0) * (static_cast<float>(k) / SEG);
        const sf::Vector2f d = ui::dirDeg(a);
        band.append(sf::Vertex{m_pivot + d * RADIUS_IN,  col});
        band.append(sf::Vertex{m_pivot + d * RADIUS_OUT, col});
    }
    window.draw(band);
}

// 档位箭头：细等腰三角，尖端在内侧（靠圆心）、底边在外侧 —— 取代原档位文字。
// 沿半径方向求尖端与两个底角，切向 = 半径方向转 90°。
void ReactorTelegraphControl::drawArrow(sf::RenderWindow& window, int slot,
                                        bool active) const {
    const sf::Vector2f d = ui::dirDeg(slotCenterDeg(slot));
    const sf::Vector2f tangent(-d.y, d.x);
    const sf::Vector2f tip   = m_pivot + d * (RADIUS_MID - ARROW_LEN * 0.5f);
    const sf::Vector2f base1 = m_pivot + d * (RADIUS_MID + ARROW_LEN * 0.5f) + tangent * ARROW_HALF_W;
    const sf::Vector2f base2 = m_pivot + d * (RADIUS_MID + ARROW_LEN * 0.5f) - tangent * ARROW_HALF_W;

    sf::ConvexShape tri(3);
    tri.setPoint(0, tip);
    tri.setPoint(1, base1);
    tri.setPoint(2, base2);
    tri.setFillColor(active ? ARROW_ACTIVE : ARROW_IDLE);
    window.draw(tri);
}

void ReactorTelegraphControl::render(sf::RenderWindow& window) {
    // ── 5 段扇弧（当前档位高亮）──
    for (int i = 0; i < SLOT_COUNT; ++i)
        drawArc(window, i, i == m_slot);

    // ── 5 枚档位箭头（取代原档位文字）──
    for (int i = 0; i < SLOT_COUNT; ++i)
        drawArrow(window, i, i == m_slot);

    // ── 当前档位中文读数：弧带内侧固定位置，正立不旋转 ──
    m_text.setText(kSlots[m_slot].labelZh);   // const char* 重载：内部按 UTF-8 解释
    m_text.setColor(STATUS_TEXT);
    m_text.setCentered(m_pivot + ui::dirDeg(STATUS_ANGLE) * STATUS_RADIUS);
    m_text.setRotation(0.f);
    m_text.draw(window);
}
