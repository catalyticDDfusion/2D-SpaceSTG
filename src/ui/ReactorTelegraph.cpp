#include "ReactorTelegraph.h"
#include "Utility.h"
#include "layout/TelegraphLayout.h"
#include <algorithm>
#include <cmath>
#include <cstring>

using namespace TelegraphLayout;

namespace {

constexpr float kPI = 3.14159265f;

// 档位表：顺序 = 从正下(90°)到正左(180°)，与 TelegraphLayout 注释一致
struct SlotDef {
    const char*   label;
    UICommandType cmd;
};
const SlotDef kSlots[SLOT_COUNT] = {
    {"DEPRESS",  UICommandType::ReactorDepress},
    {"FLANK",    UICommandType::ReactorCombat},    // 原 "COMBAT"：油门 Z/X 可调的全功率档
    {"IDLE",     UICommandType::ReactorStandby},   // 原 "STANDBY"：固定 10 MPa 低功率稳态
    {"STARTUP",  UICommandType::ReactorStartup},
    {"SHUTDOWN", UICommandType::ReactorShutdown},
};

float toRad(float deg) { return deg * kPI / 180.f; }

sf::Vector2f dirDeg(float deg) {
    const float r = toRad(deg);
    return {std::cos(r), std::sin(r)};
}

// 档位 i 的中心角
float slotCenterDeg(int i) {
    return ANGLE_START + (static_cast<float>(i) + 0.5f) * SLOT_DEG;
}

} // namespace

ReactorTelegraphControl::ReactorTelegraphControl()
    : m_text(getSharedFont(), "", ITEM_FONT)
{
    m_text.setFillColor(TEXT_IDLE);
    m_cursorDeg = slotCenterDeg(m_targetSlot);
}

// ============================================================
// 数据绑定 / 动画
// ============================================================

void ReactorTelegraphControl::bind(const TelemetrySnapshot& snap) {
    if (!snap.reactorMode) return;
    for (int i = 0; i < SLOT_COUNT; ++i) {
        if (std::strcmp(snap.reactorMode, kSlots[i].label) == 0) {
            m_targetSlot = i;
            return;
        }
    }
}

void ReactorTelegraphControl::update(float dt) {
    // 阻尼弹簧吸附到目标档位中心角（车钟手感）
    const float target = slotCenterDeg(m_targetSlot);
    const float acc = SPRING_K * (target - m_cursorDeg) - DAMP_C * m_cursorVel;
    m_cursorVel += acc * dt;
    m_cursorDeg += m_cursorVel * dt;
}

// ============================================================
// 几何 / 交互
// ============================================================

int ReactorTelegraphControl::slotAtPixel(const sf::Vector2f& pixel) const {
    const sf::Vector2f rel = pixel - m_pivot;
    const float r = std::hypot(rel.x, rel.y);
    if (r < RADIUS_IN || r > RADIUS_OUT) return -1;

    float deg = std::atan2(rel.y, rel.x) * 180.f / kPI;
    if (deg < 0.f) deg += 360.f;
    if (deg < ANGLE_START || deg > ANGLE_START + ANGLE_SWEEP) return -1;

    int slot = static_cast<int>((deg - ANGLE_START) / SLOT_DEG);
    slot = std::clamp(slot, 0, SLOT_COUNT - 1);
    return slot;
}

void ReactorTelegraphControl::handleEvent(const sf::Event& event,
                                          const sf::RenderWindow& window,
                                          CommandQueue& cmdQueue) {
    (void)window;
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
        const sf::Vector2f d = dirDeg(a);
        band.append(sf::Vertex{m_pivot + d * RADIUS_IN,  col});
        band.append(sf::Vertex{m_pivot + d * RADIUS_OUT, col});
    }
    window.draw(band);
}

void ReactorTelegraphControl::render(sf::RenderWindow& window) {
    // 当前档位 = 离游标最近的槽位（动画期间也能正确高亮）
    const float rel = (m_cursorDeg - ANGLE_START) / SLOT_DEG;
    const int activeSlot = std::clamp(static_cast<int>(rel), 0, SLOT_COUNT - 1);

    // ── 5 段扇弧 ──
    for (int i = 0; i < SLOT_COUNT; ++i)
        drawArc(window, i, i == activeSlot);

    // ── 档位名（径向排布）──
    for (int i = 0; i < SLOT_COUNT; ++i) {
        const float deg = slotCenterDeg(i);
        const sf::Vector2f pos = m_pivot + dirDeg(deg) * RADIUS_MID;

        m_text.setString(sf::String::fromUtf8(kSlots[i].label,
                                              kSlots[i].label + std::strlen(kSlots[i].label)));
        m_text.setFillColor(i == activeSlot ? TEXT_ACTIVE : TEXT_IDLE);
        const sf::FloatRect lb = m_text.getLocalBounds();
        m_text.setOrigin(lb.position + lb.size * 0.5f);
        m_text.setPosition(pos);
        // 径向：文字沿半径方向；角度落在左半侧时翻转 180° 保持正立可读
        float rot = deg;
        if (rot > 90.f && rot < 270.f) rot -= 180.f;
        m_text.setRotation(sf::degrees(rot));
        window.draw(m_text);
    }

    // ── 游标：最外缘、朝内的细等腰三角 ──
    const sf::Vector2f d = dirDeg(m_cursorDeg);
    const sf::Vector2f tangent(-d.y, d.x);
    const sf::Vector2f tip  = m_pivot + d * (RADIUS_OUT - CURSOR_LEN);
    const sf::Vector2f base1 = m_pivot + d * RADIUS_OUT + tangent * CURSOR_HALF_W;
    const sf::Vector2f base2 = m_pivot + d * RADIUS_OUT - tangent * CURSOR_HALF_W;

    sf::ConvexShape tri(3);
    tri.setPoint(0, tip);
    tri.setPoint(1, base1);
    tri.setPoint(2, base2);
    tri.setFillColor(CURSOR);
    window.draw(tri);
}
