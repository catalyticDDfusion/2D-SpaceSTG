#include "ReactorTelegraph.h"
#include "UiMath.h"           // ui::dirDeg
#include "core/Constants.h"   // Const::PI
#include "layout/TelegraphLayout.h"
#include <algorithm>
#include <cmath>
#include <cstring>

using namespace TelegraphLayout;

namespace {

// 档位表：顺序 = 从正下(90°)到正左(180°)，与 TelegraphLayout 注释一致
struct SlotDef {
    const char*   label;
    UICommandType cmd;
};
const SlotDef kSlots[SLOT_COUNT] = {
    {"FLANK",    UICommandType::ReactorCombat},    // 原 "COMBAT"：油门 Z/X 可调的全功率档
    {"IDLE",     UICommandType::ReactorStandby},   // 原 "STANDBY"：固定 10 MPa 低功率稳态
    {"STARTUP",  UICommandType::ReactorStartup},
    {"SHUTDOWN", UICommandType::ReactorShutdown},
};

// 档位 i 的中心角
float slotCenterDeg(int i) {
    return ANGLE_START + (static_cast<float>(i) + 0.5f) * SLOT_DEG;
}

} // namespace

ReactorTelegraphControl::ReactorTelegraphControl()
{
    m_text.setCharacterSize(ITEM_FONT);
    m_text.setColor(TEXT_IDLE);
    m_cursorDeg = slotCenterDeg(m_actualSlot);
    m_targetDeg = slotCenterDeg(m_targetSlot);
}

// ============================================================
// 数据绑定 / 动画
// ============================================================

void ReactorTelegraphControl::bind(const TelemetrySnapshot& snap) {
    if (!snap.reactorMode) return;
    for (int i = 0; i < SLOT_COUNT; ++i) {
        if (std::strcmp(snap.reactorMode, kSlots[i].label) == 0) {
            m_actualSlot = i;
            if (!m_targetSet) {       // 玩家还没下过令 → 目标跟实际（直接就位，不播动画）
                m_targetSlot = i;
                m_targetDeg  = slotCenterDeg(i);
            }
            return;
        }
    }
}

void ReactorTelegraphControl::update(float dt) {
    // 阻尼弹簧：外箭追【目标档位】(UI)，内箭追【实际档位】(遥测)
    auto springTo = [&](float& deg, float& vel, float to) {
        const float acc = SPRING_K * (to - deg) - DAMP_C * vel;
        vel += acc * dt;
        deg += vel * dt;
    };
    springTo(m_targetDeg, m_targetVel, slotCenterDeg(m_targetSlot));
    springTo(m_cursorDeg, m_cursorVel, slotCenterDeg(m_actualSlot));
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

bool ReactorTelegraphControl::handleEvent(const sf::Event& event,
                                          const sf::RenderWindow& window,
                                          CommandQueue& cmdQueue) {
    (void)window;
    if (const auto* mb = event.getIf<sf::Event::MouseButtonPressed>()) {
        if (mb->button != sf::Mouse::Button::Left) return false;
        const sf::Vector2f p(static_cast<float>(mb->position.x),
                             static_cast<float>(mb->position.y));
        const int slot = slotAtPixel(p);
        if (slot >= 0) {
            m_targetSlot = slot;       // UI 自己记下目标（遥测回的是实际值，不是它）
            m_targetSet  = true;
            cmdQueue.push(kSlots[slot].cmd);
            return true;
        }
    }
    return false;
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

void ReactorTelegraphControl::render(sf::RenderWindow& window) {
    // 高亮 = 离内箭最近的槽位（内箭弹簧追实际档位 ⇒ 稳态即实际，动画期间不跳）
    const float rel = (m_cursorDeg - ANGLE_START) / SLOT_DEG;
    const int activeSlot = std::clamp(static_cast<int>(rel), 0, SLOT_COUNT - 1);

    // ── 5 段扇弧 ──
    for (int i = 0; i < SLOT_COUNT; ++i)
        drawArc(window, i, i == activeSlot);

    // ── 档位名（径向排布）──
    for (int i = 0; i < SLOT_COUNT; ++i) {
        const float deg = slotCenterDeg(i);
        const sf::Vector2f pos = m_pivot + ui::dirDeg(deg) * RADIUS_MID;

        m_text.setText(kSlots[i].label);   // const char* 重载：内部按 UTF-8 解释
        m_text.setColor(i == activeSlot ? TEXT_ACTIVE : TEXT_IDLE);
        m_text.setCentered(pos);
        // 径向：文字沿半径方向；角度落在左半侧时翻转 180° 保持正立可读
        float rot = deg;
        if (rot > 90.f && rot < 270.f) rot -= 180.f;
        m_text.setRotation(rot);
        m_text.draw(window);
    }

    // ── 游标：内外两枚（外 = 目标档位、内 = 当前角度），均朝圆心 ──
    auto drawCursor = [&](float deg, float rOut, const sf::Color& col) {
        const sf::Vector2f d = ui::dirDeg(deg);
        const sf::Vector2f tangent(-d.y, d.x);
        sf::ConvexShape tri(3);
        tri.setPoint(0, m_pivot + d * (rOut - CURSOR_LEN));
        tri.setPoint(1, m_pivot + d * rOut + tangent * CURSOR_HALF_W);
        tri.setPoint(2, m_pivot + d * rOut - tangent * CURSOR_HALF_W);
        tri.setFillColor(col);
        window.draw(tri);
    };
    drawCursor(m_targetDeg, RADIUS_OUT, CURSOR_OUTER);                              // 外：目标（弹簧缓动）
    drawCursor(m_cursorDeg, RADIUS_OUT - CURSOR_LEN - CURSOR_SEP, CURSOR_INNER);    // 内：实际（弹簧缓动）
}
