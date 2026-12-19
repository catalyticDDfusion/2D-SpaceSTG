#include "aimBox.h"
#include "core/Constants.h"   // Const::PI
#include "../core/Palette.h"   // 配色真源
#include "../core/Body.h"
#include "../entity/ShipEntity.h"
#include "../entity/ShipEnemy.h"
#include "../entities/Missile.h"
#include "FireControl.h"
#include "core/Nagv.h"
#include <cmath>
#include <cstdint>
#include <algorithm>
#include <limits>
#include <SFML/Graphics.hpp>

// 配色：一律走 core/Palette.h（唯一真源）—— 阵营 / 威胁处置 / 中性色都在那里，
//   本文件不写字面量（也不在此列色值，避免与真源脱节）。

bool AimBox::getOffScreenEdge(const sf::View& view, sf::Vector2f& edgePos, sf::Vector2f& dir, float paddingTarget) const {
    sf::Vector2f center = view.getCenter();
    sf::Vector2f size = view.getSize();
    sf::FloatRect viewBounds(sf::Vector2f(center.x - size.x / 2.f, center.y - size.y / 2.f), size);

    if (viewBounds.contains(targetPos)) {
        return false;
    }

    sf::Vector2f diff = targetPos - center;
    float len = std::sqrt(diff.x * diff.x + diff.y * diff.y);
    if (len != 0) {
        dir = diff / len;
    } else {
        dir = sf::Vector2f(0, -1);
    }

    float halfW = (size.x / 2.f) - paddingTarget;
    float halfH = (size.y / 2.f) - paddingTarget;

    if (halfW < 1.0f) halfW = 1.0f;
    if (halfH < 1.0f) halfH = 1.0f;

    float t_x = std::numeric_limits<float>::max();
    float t_y = std::numeric_limits<float>::max();

    if (dir.x != 0) t_x = std::abs(halfW / dir.x);
    if (dir.y != 0) t_y = std::abs(halfH / dir.y);

    float t = std::min(t_x, t_y);
    edgePos = center + dir * t;

    return true;
}


Body* AimBox::hitTest(sf::Vector2i screenPos) const {
    for (const auto& [body, sp] : m_hitCache) {
        float dx = static_cast<float>(screenPos.x) - sp.x;
        float dy = static_cast<float>(screenPos.y) - sp.y;
        if (dx * dx + dy * dy < 30.f * 30.f) return body;
    }
    return nullptr;
}


namespace {

constexpr float kRegionArmPx       = 26.f;   // ∟ 臂长
constexpr float kRegionArmMaxRatio = 0.5f;   // 臂长上限 = 矩形半边长 × 此值
constexpr float kRegionThickPx     = 4.f;    // ∟ 笔画粗
constexpr float kArrowGapPx        = 16.f;   // ↓ 箭头尖端与矩形上边的间距
constexpr float kArrowHalfWPx      = 9.f;    // ↓ 箭头半宽
constexpr float kArrowHeightPx     = 14.f;   // ↓ 箭头高

// 乘透明度：alpha 在【原色自带 alpha】基础上再乘 t（不是覆盖）——
// 否则 threatMarkColor 里设的 alpha 会被这里抹掉。
sf::Color fade(const sf::Color& c, float t) {
    return sf::Color(c.r, c.g, c.b, static_cast<uint8_t>(c.a * t));
}

// ── 相对速度箭头 ──
// 箭头长度 = kRelVelArrowTime × |Vrel|（【固定屏幕像素】，不随缩放变化）。
constexpr float kRelVelArrowTime = 0.2f;

constexpr float kLeadNearAabbPx = 60.f;

// ── 舰船瞄准框：贴合装甲投影包围盒的四角细括号 ──
constexpr float kShipBracketPadPx          = 8.f;     // 角标在包围盒外扩
constexpr float kShipBracketMinExtentPx    = 56.f;    // 角标框最小外边长（屏幕像素）
constexpr float kShipBracketMinGapPx       = 8.f;     // 同边相邻角标之间至少保留的空隙
constexpr float kShipBracketArmPx          = 14.f;    // 常态臂长
constexpr float kShipBracketArmHoverPx     = 17.f;    // 悬停臂长
constexpr float kShipBracketArmLockedPx    = 20.f;    // 锁定臂长
constexpr float kShipBracketThicknessPx    = 2.f;     // 常态线宽
constexpr float kShipBracketFocusThickPx   = 2.5f;    // 悬停/锁定线宽
constexpr std::uint8_t kShipBracketAlphaIdle   = 100;
constexpr std::uint8_t kShipBracketAlphaHover  = 160;
constexpr std::uint8_t kShipBracketAlphaLocked = 230;
constexpr float kShipCenterDotPx           = 2.5f;    // 悬停/锁定中心点半径
constexpr float kLeadRingRadiusPx          = 5.f;     // 提前量空心小圆环
constexpr float kLeadRingThicknessPx       = 2.f;
constexpr float kLeadAlphaScale            = 0.65f;   // 预瞄点比目标框淡
constexpr float kShipEdgeArrowPx           = 12.f;    // 屏外空心小三角

// ── 命中提前量 ──
// 预瞄框位置 = 瞄准射线(玩家位置 + aimDir) ∩ 相对速度直线(目标位置 + Vrel)。
//   Vrel = 目标速度 − 玩家速度；只要落在【直线】上即可，不要求碰到箭头线段。
struct Lead { sf::Vector2f pos; bool valid = false; };

Lead computeLead(const ShipEntity& player, sf::Vector2f tPos, sf::Vector2f tVel) {
    Lead L;
    sf::Vector2f aimDir = perpPropUnitVector(
        player.getPosition(), player.getVelocity(), tPos, tVel, player.getBulletSpeed());
    if (aimDir.x == 0.f && aimDir.y == 0.f) return L;
    sf::Vector2f p = player.getPosition();
    sf::Vector2f relVel = tVel - player.getVelocity();
    // 解 p + s·aimDir = tPos + u·relVel，取 cross 消去 u。
    float denom = aimDir.x * relVel.y - aimDir.y * relVel.x;   // cross(aimDir, relVel)
    if (std::abs(denom) < 1e-6f) return L;                     // 平行/相对静止 → 无交点
    sf::Vector2f dp = tPos - p;
    float s = (dp.x * relVel.y - dp.y * relVel.x) / denom;     // 交点沿 aimDir 的参数
    if (s <= 0.f) return L;                                    // 交点在玩家身后 → 不画
    L.pos = p + aimDir * s;
    L.valid = true;
    return L;
}

void drawEdgeMarker(sf::RenderTarget& w, sf::Vector2f edgePos, sf::Vector2f dir,
                    sf::Color color, float zoom, const sf::RenderStates& rs = {}) {
    sf::RectangleShape r(sf::Vector2f(18.f * zoom, 9.f * zoom));
    r.setOrigin(sf::Vector2f(9.f * zoom, 4.5f * zoom));
    r.setPosition(edgePos);
    r.setFillColor(color);
    r.setRotation(sf::degrees(std::atan2(dir.y, dir.x) * 180.f / Const::PI));
    w.draw(r, rs);
}

void drawRegionCorners(sf::RenderTarget& w, sf::Vector2f center,
                       float halfW, float halfH, float len, float thickness,
                       sf::Color color) {
    // ★ 竖臂余段长度 = armLen - thickness，必须非负
    const float armLen = std::max(len, thickness);

    for (int sx = -1; sx <= 1; sx += 2) {
        for (int sy = -1; sy <= 1; sy += 2) {
            const float cx = center.x + static_cast<float>(sx) * halfW;
            const float cy = center.y + static_cast<float>(sy) * halfH;
            // 朝矩形内部的方向（±1）：左侧角(sx=-1)的内部在 +x，故取反号
            const float inX = -static_cast<float>(sx);
            const float inY = -static_cast<float>(sy);

            const float hx0 = std::min(cx, cx + inX * armLen);
            const float hx1 = std::max(cx, cx + inX * armLen);
            const float hy0 = std::min(cy, cy + inY * thickness);
            const float hy1 = std::max(cy, cy + inY * thickness);
            sf::RectangleShape hArm(sf::Vector2f(hx1 - hx0, hy1 - hy0));
            hArm.setPosition(sf::Vector2f(hx0, hy0));
            hArm.setFillColor(color);
            w.draw(hArm);

            const float vx0 = std::min(cx, cx + inX * thickness);
            const float vx1 = std::max(cx, cx + inX * thickness);
            const float vy0 = std::min(cy + inY * thickness, cy + inY * armLen);
            const float vy1 = std::max(cy + inY * thickness, cy + inY * armLen);
            sf::RectangleShape vArm(sf::Vector2f(vx1 - vx0, vy1 - vy0));
            vArm.setPosition(sf::Vector2f(vx0, vy0));
            vArm.setFillColor(color);
            w.draw(vArm);
        }
    }
}

// 主力舰角标几何：贴合目标装甲包围盒，外扩 pad 并保证最小边长。
sf::FloatRect shipMarkRect(const Body* targetBody, sf::Vector2f targetPos, float zoom) {
    sf::FloatRect hull = targetBody ? targetBody->getBounds()
        : sf::FloatRect({targetPos.x - 18.f * zoom, targetPos.y - 18.f * zoom},
                        {36.f * zoom, 36.f * zoom});
    if (!(hull.size.x > 0.f) || !(hull.size.y > 0.f))
        hull = sf::FloatRect({targetPos.x - 18.f * zoom, targetPos.y - 18.f * zoom},
                             {36.f * zoom, 36.f * zoom});
    const float pad = kShipBracketPadPx * zoom;
    const sf::Vector2f hullCenter(hull.position.x + hull.size.x * 0.5f,
                                  hull.position.y + hull.size.y * 0.5f);
    const float markW = std::max(hull.size.x + 2.f * pad, kShipBracketMinExtentPx * zoom);
    const float markH = std::max(hull.size.y + 2.f * pad, kShipBracketMinExtentPx * zoom);
    return sf::FloatRect({hullCenter.x - markW * 0.5f, hullCenter.y - markH * 0.5f},
                         {markW, markH});
}

// ── 相对速度箭头：自 origin 沿 dir(单位向量) 画箭头 ──
// lenPx 是【固定屏幕像素】长度（不随缩放变化）；内部 ×zoom 折算成世界尺寸。
void drawRelVelArrow(sf::RenderTarget& w, sf::Vector2f origin, sf::Vector2f dir,
                     float lenPx, sf::Color color, float zoom, const sf::RenderStates& rs = {}) {
    if (lenPx <= 1e-3f) return;
    const float headLenPx  = 8.f;   // 箭头高
    const float headHalfPx = 4.f;    // 箭头半宽
    const float thickPx    = 1.f;    // 杆粗

    const float worldLen = lenPx * zoom;          // 屏幕像素 → 世界长度
    const float headLenW = headLenPx * zoom;
    const float thickW   = thickPx * zoom;
    const float shaftW   = std::max(worldLen - headLenW, 0.f);
    const float angleDeg = std::atan2(dir.y, dir.x) * 180.f / Const::PI;

    sf::RectangleShape shaft(sf::Vector2f(shaftW, thickW));
    shaft.setOrigin(sf::Vector2f(0.f, thickW / 2.f));
    shaft.setPosition(origin);
    shaft.setRotation(sf::degrees(angleDeg));
    shaft.setFillColor(color);
    w.draw(shaft, rs);

    sf::ConvexShape head;
    head.setPointCount(3);
    head.setPoint(0, sf::Vector2f(0.f, 0.f));                              // 尖端
    head.setPoint(1, sf::Vector2f(-headLenW, -headHalfPx * zoom));
    head.setPoint(2, sf::Vector2f(-headLenW,  headHalfPx * zoom));
    head.setPosition(origin + dir * worldLen);
    head.setRotation(sf::degrees(angleDeg));
    head.setFillColor(color);
    w.draw(head, rs);
}

// 屏外舰船目标：朝外的细线空心小三角。
void drawShipEdgeArrow(sf::RenderTarget& w, sf::Vector2f edgePos, sf::Vector2f dir,
                       sf::Color color, float zoom) {
    if (!(zoom > 0.f)) return;
    const float size = kShipEdgeArrowPx * zoom;
    sf::ConvexShape tri(3);
    tri.setPoint(0, sf::Vector2f( size * 0.55f, 0.f));
    tri.setPoint(1, sf::Vector2f(-size * 0.45f, -size * 0.42f));
    tri.setPoint(2, sf::Vector2f(-size * 0.45f,  size * 0.42f));
    tri.setFillColor(sf::Color::Transparent);
    tri.setOutlineColor(color);
    tri.setOutlineThickness(kShipBracketThicknessPx * zoom);
    tri.setPosition(edgePos);
    tri.setRotation(sf::degrees(std::atan2(dir.y, dir.x) * 180.f / Const::PI));
    w.draw(tri);
}

// 四撇准星（以 center 为中心，四条由 innerGap 起沿 baseAngle+i·90° 方向延伸的短线）。
// playerBox(45°) 与 MouseCrosshair(0°) 同骨架，统一到此。baseAngle 用度。
void drawFourStrokes(sf::RenderTarget& w, sf::Vector2f center,
                     float thickness, float length, float innerGap,
                     float baseAngleDeg, sf::Color color) {
    for (int i = 0; i < 4; ++i) {
        sf::RectangleShape rect(sf::Vector2f(length, thickness));
        rect.setOrigin(sf::Vector2f(0, thickness / 2.f));
        float angle = baseAngleDeg + i * 90.f;
        float radAngle = angle * Const::PI / 180.f;
        sf::Vector2f startPos = center
            + sf::Vector2f(std::cos(radAngle), std::sin(radAngle)) * innerGap;
        rect.setPosition(startPos);
        rect.setRotation(sf::degrees(angle));
        rect.setFillColor(color);
        w.draw(rect);
    }
}

}  // namespace


sf::Color threatMarkColor(ThreatMark m) {
    switch (m) {
        case ThreatMark::Tracked:       return Palette::alpha(Palette::THREAT_TRACKED, 196);        // 暗红
        case ThreatMark::CiwsCandidate: return Palette::alpha(Palette::THREAT_CIWS_CANDIDATE, 196); // 中红
        case ThreatMark::Intercepted:   return Palette::alpha(Palette::THREAT_INTERCEPTED, 196);    // 亮红
        case ThreatMark::CiwsTarget:    return Palette::alpha(Palette::THREAT_CIWS_TARGET, 255);    // 高亮红
        case ThreatMark::None: default: return Palette::alpha(Palette::ENEMY_MISSILE, 128);         // 基础敌色
    }
}

ThreatMark enemyMissileMark(const FireControl& fc, const Missile& m) {
    const SensorTrack* tr = fc.trackFor(m.getId());
    if (!tr)                                return ThreatMark::None;
    if (tr->ciwsTarget)                     return ThreatMark::CiwsTarget;
    if (fc.interceptorCount(m.getId()) > 0) return ThreatMark::Intercepted;
    if (tr->ciwsCandidate)                  return ThreatMark::CiwsCandidate;
    return ThreatMark::Tracked;
}

bool AimBox::isOffScreen(const sf::View& view, float zoom) const {
    sf::Vector2f p, d;
    return getOffScreenEdge(view, p, d, 20.f * zoom);
}


void enemyAimBox::drawTarget(sf::RenderTarget& window, float zoom, const ShipEntity& player,
                             sf::Vector2f targetPos, sf::Vector2f targetVel,
                             const Body* targetBody, sf::Vector2f mouseWorldPos,
                             bool forceInView) const {
    const bool locked = (player.fireControl().lockedShip() == targetBody);

    // 框住实际装甲投影包围盒，而不是所有舰船共用一个固定点框。
    const sf::FloatRect markRect = shipMarkRect(targetBody, targetPos, zoom);
    const sf::Vector2f hullCenter(markRect.position.x + markRect.size.x * 0.5f,
                                  markRect.position.y + markRect.size.y * 0.5f);
    const bool hovered = markRect.contains(mouseWorldPos);

    const std::uint8_t alpha = locked ? kShipBracketAlphaLocked
                              : hovered ? kShipBracketAlphaHover
                                        : kShipBracketAlphaIdle;
    const sf::Color col = Palette::alpha(Palette::ENEMY_RED, alpha);
    sf::Vector2f edgePos, dir;
    if (!forceInView && getOffScreenEdge(window.getView(), edgePos, dir, 20.f * zoom)) {
        drawShipEdgeArrow(window, edgePos, dir, col, zoom);
        return;
    }

    const float armPx = locked ? kShipBracketArmLockedPx
                      : hovered ? kShipBracketArmHoverPx
                                : kShipBracketArmPx;
    const float thicknessPx = (locked || hovered) ? kShipBracketFocusThickPx
                                                  : kShipBracketThicknessPx;
    const sf::Vector2f& center = hullCenter;
    const float halfW = markRect.size.x * 0.5f;
    const float halfH = markRect.size.y * 0.5f;
    const float thickness = thicknessPx * zoom;
    // 臂长永远给同边留出间隙，避免四个 L 接成完整矩形。
    const float maxArm = std::min(halfW, halfH) - kShipBracketMinGapPx * 0.5f * zoom;
    const float arm = std::max(0.f, std::min(armPx * zoom, maxArm));
    drawRegionCorners(window, center, halfW, halfH, arm, thickness, col);

    // 相对速度箭头只在当前关注目标上出现，平时让舰体保持干净。
    if (locked || hovered) {
        const sf::Vector2f relVel = targetVel - player.getVelocity();
        const float relSpeed = std::sqrt(relVel.x * relVel.x + relVel.y * relVel.y);
        if (relSpeed > 1e-4f)
            drawRelVelArrow(window, center, relVel / relSpeed,
                            kRelVelArrowTime * relSpeed, col, zoom);
        const float dotR = kShipCenterDotPx * zoom;
        sf::CircleShape dot(dotR);
        dot.setOrigin({dotR, dotR});
        dot.setPosition(center);
        dot.setFillColor(col);
        window.draw(dot);
    }

    // 提前量改成独立的空心小圆环：仅在解算有效且鼠标靠近目标时出现。
    const float leadRange = kLeadNearAabbPx * zoom;
    const float dx = std::max({markRect.position.x - mouseWorldPos.x, 0.f,
                               mouseWorldPos.x - (markRect.position.x + markRect.size.x)});
    const float dy = std::max({markRect.position.y - mouseWorldPos.y, 0.f,
                               mouseWorldPos.y - (markRect.position.y + markRect.size.y)});
    const Lead lead = computeLead(player, targetPos, targetVel);
    if (lead.valid && dx * dx + dy * dy <= leadRange * leadRange) {
        const float ringR = kLeadRingRadiusPx * zoom;
        sf::CircleShape ring(ringR);
        ring.setOrigin({ringR, ringR});
        ring.setPosition(lead.pos);
        ring.setFillColor(sf::Color::Transparent);
        ring.setOutlineThickness(kLeadRingThicknessPx * zoom);
        ring.setOutlineColor(Palette::alpha(Palette::ENEMY_RED,
            static_cast<std::uint8_t>(static_cast<float>(alpha) * kLeadAlphaScale)));
        window.draw(ring);
    }
}

void enemyAimBox::draw(sf::RenderTarget& window, float zoom,
                        const ShipEntity& player, sf::Vector2f mouseWorldPos) {
    drawTarget(window, zoom, player, targetPos, targetVel, m_owner, mouseWorldPos, false);
}

void enemyAimBox::drawFor(sf::RenderTarget& target, float zoom, const ShipEntity& player,
                          const Body& shipTarget, sf::Vector2f mouseWorldPos,
                          bool forceInView) const {
    drawTarget(target, zoom, player, shipTarget.getPosition(), shipTarget.getVelocity(),
               &shipTarget, mouseWorldPos, forceInView);
}


void enemyMissileAimBox::draw(sf::RenderTarget& window, float zoom,
                              const ShipEntity&, sf::Vector2f) {
    sf::Vector2f edgePos, dir;
    // 屏外标记用色：调用方显式指定（敌我/威胁状态不同）；未指定则按威胁状态取。
    const sf::Color col = m_edgeColorSet ? m_edgeColor
                                         : fade(threatMarkColor(m_threatMark), transparency);

    if (getOffScreenEdge(window.getView(), edgePos, dir, 20.f * zoom)) {
        drawShipEdgeArrow(window, edgePos, dir, col, zoom);
    }
}


void missileGroupBox::draw(sf::RenderTarget& window, float zoom,
                           const ShipEntity& player, sf::Vector2f) {
    // ★ 组中心屏外 → 不画（分组框不做屏幕边缘标记）
    sf::Vector2f edgePos, dir;
    if (getOffScreenEdge(window.getView(), edgePos, dir, 20.f * zoom)) return;

    const sf::Color col = fade(Palette::GROUP_BOX, transparency);   // 中性色

    sf::RectangleShape rect(sf::Vector2f(m_halfSize.x * 2.f, m_halfSize.y * 2.f));
    rect.setOrigin(m_halfSize);
    rect.setPosition(targetPos);
    rect.setFillColor(sf::Color::Transparent);
    rect.setOutlineColor(col);
    rect.setOutlineThickness(2.f * zoom);
    window.draw(rect);
    // ★ 组内导弹的速度已由轨迹拖尾表达，框内不画相对速度箭头。
}


void debrisBox::draw(sf::RenderTarget& window, float zoom,
                     const ShipEntity& player, sf::Vector2f) {
    sf::Vector2f edgePos, dir;
    const sf::Color col = fade(Palette::WRECK, transparency);

    if (getOffScreenEdge(window.getView(), edgePos, dir, 20.f * zoom)) {
        drawShipEdgeArrow(window, edgePos, dir, col, zoom);
    } else {
        const sf::FloatRect markRect = shipMarkRect(m_owner, targetPos, zoom);
        const sf::Vector2f center(markRect.position.x + markRect.size.x * 0.5f,
                                  markRect.position.y + markRect.size.y * 0.5f);
        const float halfW = markRect.size.x * 0.5f;
        const float halfH = markRect.size.y * 0.5f;
        const float maxArm = std::min(halfW, halfH) - kShipBracketMinGapPx * 0.5f * zoom;
        const float arm = std::max(0.f, std::min(kShipBracketArmPx * zoom, maxArm));
        drawRegionCorners(window, center, halfW, halfH, arm,
                          kShipBracketThicknessPx * zoom, col);
    }
}


namespace {
// 拖尾：Catmull-Rom 每段细分数（越大越圆滑；2 s / 16 点下两点间距仅百余米，2 份足够）
constexpr int kTrailSubdiv = 2;

// 采样与透明度渐变共用：对每个曲线细分段回调 (a, ca, b, cb)。
template <typename Emit>
void forEachTrailSegment(const Missile& m, sf::Color color, sf::Vector2f playerPos,
                         Emit&& emit) {
    const int n = m.trailCount();
    if (n < 2) return;   // 不足两点画不出线

    // 控制点 = 历史采样（最旧 → 最新），全部已是【玩家相对坐标】。
    // ★ 当前位置【不参与】曲线：它一旦当控制点，就会带动最后一小段的起点切线，
    //   让头部每 1/8 s 甩一下。曲线只由采样点决定 ⇒ 每帧形状一致，头段单独接。
    sf::Vector2f pts[Missile::kTrailPoints];
    for (int i = 0; i < n; ++i) pts[i] = m.trailAt(i);

    // 透明度按【点龄】连续计算（秒）：最新采样 = 距上次采样的时间，最旧 = 满窗。
    // ★ 不能按索引比例算 —— 环形缓冲每加一个点，所有点的索引整体挪一格，
    //   按索引算会让整条拖尾的亮度每次采样跳一级（7.5 Hz 的脉动）。
    const float timer = m.trailTimer();
    auto ageOf = [&](int i) {
        return static_cast<float>(n - 1 - i) * Missile::kTrailInterval_s + timer;
    };
    auto pushSeg = [&](sf::Vector2f a, float ageA, sf::Vector2f b, float ageB) {
        const float ga = std::clamp(1.f - ageA / Missile::kTrailWindow_s, 0.f, 1.f);
        const float gb = std::clamp(1.f - ageB / Missile::kTrailWindow_s, 0.f, 1.f);
        sf::Color ca = color, cb = color;
        ca.a = static_cast<std::uint8_t>(static_cast<float>(color.a) * ga);
        cb.a = static_cast<std::uint8_t>(static_cast<float>(color.a) * gb);
        emit(a, ca, b, cb);
    };

    for (int i = 0; i + 1 < n; ++i) {
        // 端点用自身复制（Catmull-Rom 需要前后各一个控制点）
        const sf::Vector2f p0 = pts[(i > 0) ? i - 1 : 0];
        const sf::Vector2f p1 = pts[i];
        const sf::Vector2f p2 = pts[i + 1];
        const sf::Vector2f p3 = pts[(i + 2 < n) ? i + 2 : n - 1];
        const float a0 = ageOf(i), a1 = ageOf(i + 1);

        sf::Vector2f prev    = p1;
        float        prevAge = a0;
        for (int s = 1; s <= kTrailSubdiv; ++s) {
            const float t  = static_cast<float>(s) / static_cast<float>(kTrailSubdiv);
            const float t2 = t * t, t3 = t2 * t;
            const sf::Vector2f q(
                0.5f * (2.f * p1.x + (-p0.x + p2.x) * t
                      + (2.f * p0.x - 5.f * p1.x + 4.f * p2.x - p3.x) * t2
                      + (-p0.x + 3.f * p1.x - 3.f * p2.x + p3.x) * t3),
                0.5f * (2.f * p1.y + (-p0.y + p2.y) * t
                      + (2.f * p0.y - 5.f * p1.y + 4.f * p2.y - p3.y) * t2
                      + (-p0.y + 3.f * p1.y - 3.f * p2.y + p3.y) * t3));
            const float age = a0 + (a1 - a0) * t;
            pushSeg(prev, prevAge, q, age);
            prev    = q;
            prevAge = age;
        }
    }

    // 头部：最后一个采样点 → 当前位置。曲线已冻结，这里只是把线平滑地拉长。
    pushSeg(pts[n - 1], ageOf(n - 1), m.getPosition() - playerPos, 0.f);
}

}  // namespace

void missileTrailMark::appendTrail(const Missile& m, sf::VertexArray& va,
                                   sf::Color color, sf::Vector2f playerPos) {
    forEachTrailSegment(m, color, playerPos, [&](sf::Vector2f a, sf::Color ca,
                                                 sf::Vector2f b, sf::Color cb) {
        va.append(sf::Vertex{a, ca});
        va.append(sf::Vertex{b, cb});
    });
}

void missileTrailMark::appendWideTrail(const Missile& m, sf::VertexArray& va,
                                       sf::Color color, sf::Vector2f playerPos,
                                       float halfWidth) {
    if (!(halfWidth > 0.f)) return;
    forEachTrailSegment(m, color, playerPos, [&](sf::Vector2f a, sf::Color ca,
                                                 sf::Vector2f b, sf::Color cb) {
        const sf::Vector2f d = b - a;
        const float len2 = d.x * d.x + d.y * d.y;
        if (len2 < 1e-12f) return;
        const float invLen = 1.f / std::sqrt(len2);
        const sf::Vector2f n{-d.y * invLen * halfWidth, d.x * invLen * halfWidth};
        const sf::Vector2f a0 = a + n, a1 = a - n;
        const sf::Vector2f b0 = b + n, b1 = b - n;
        va.append(sf::Vertex{a0, ca});
        va.append(sf::Vertex{b0, cb});
        va.append(sf::Vertex{b1, cb});
        va.append(sf::Vertex{a0, ca});
        va.append(sf::Vertex{b1, cb});
        va.append(sf::Vertex{a1, ca});
    });
}

namespace {
constexpr int   kSectorSegs       = 24;      // 扇形角度分段数
constexpr float kSectorNarrowDeg  = 4.f;     // 张开角低于此值 → 指向/终点棒改画窄直线
constexpr float kSectorInnerScale = 1.f;     // 内径 = 指向线起点(radius)
constexpr float kSectorOuterScale = 2.f;     // 外径 = 指向线末端(2×radius)
constexpr int   kSectorAlphaStart = 255;     // 渐变起点 alpha（满）
constexpr int   kSectorAlphaEnd   = 64;      // 渐变终点 alpha（≈25%）
}  // namespace


void playerBox::draw(sf::RenderTarget& window, float zoom,
                  const ShipEntity& player, sf::Vector2f mouseWorldPos) {
    const sf::Color col = fade(Palette::PLAYER_BLUE, transparency);
    float radius = 30.f * zoom;
    float thickness = kShipBracketThicknessPx * zoom;   // 与主力舰角标线宽对齐
    float length = 20.f * zoom;

    drawFourStrokes(window, targetPos, thickness, length, 15.f * zoom, 45.f, col);

    // 指向鼠标方向（世界坐标下的方向向量）
    sf::Vector2f toMouse = mouseWorldPos - targetPos;
    float toMouseLen = std::sqrt(toMouse.x * toMouse.x + toMouse.y * toMouse.y);
    if (toMouseLen > 0.001f) toMouse /= toMouseLen;
    else toMouse = {1.f, 0.f};

    sf::RectangleShape dirLine(sf::Vector2f(radius, thickness));
    dirLine.setOrigin(sf::Vector2f(0, thickness / 2.f));
    dirLine.setPosition(targetPos + 2.f * toMouse * radius);
    float mAngle = std::atan2(toMouse.y, toMouse.x) * 180.f / Const::PI;
    dirLine.setRotation(sf::degrees(mAngle));
    dirLine.setFillColor(col);
    window.draw(dirLine);

    // ── 预测刹车：近程扇形 + 终点窄扇形（仅 1 s 内转不到终点时） ──
    //   张开角 = min(|ω| × 1s, 刹车角距)：终点常是几圈之外，扇形按"1 s 内转过多少"截断。
    //   角度约定与 getAngle() 一致：0° = +x，顺时针（屏幕 y 向下），故直接用，不翻转 y。
    const float heading = player.getAngle();
    // 方向 = 有符号张开角的符号（渲染侧从 ω 推出）。
    const float dirSign = (m_brakeSweepDeg < 0.f) ? -1.f : 1.f;
    const float spanAbs = (m_brakeSweepDeg < 0.f) ? -m_brakeSweepDeg : m_brakeSweepDeg;

    // 环形扇区：从 startDeg 沿 dirSign 张开 spanDeg；alpha 由 a0 线性到 a1（a0==a1 → 恒定）
    auto drawSector = [&](float startDeg , float spanDeg, int a0, int a1) {
        const float rIn  = radius * kSectorInnerScale;
        const float rOut = radius * kSectorOuterScale;
        auto polar = [&](float angDeg, float r) {
            const float a = angDeg * Const::PI / 180.f;
            return sf::Vector2f(std::cos(a), std::sin(a)) * r;
        };
        auto alphaAt = [&](float t) {
            return static_cast<std::uint8_t>(a0 + (a1 - a0) * t);
        };
        sf::VertexArray fan(sf::PrimitiveType::Triangles, kSectorSegs * 6);
        for (int i = 0; i < kSectorSegs; ++i) {
            const float t0 = static_cast<float>(i) / kSectorSegs;
            const float t1 = static_cast<float>(i + 1) / kSectorSegs;
            const float ang0 = startDeg + dirSign * spanDeg * t0;
            const float ang1 = startDeg + dirSign * spanDeg * t1;
            const sf::Vector2f in0  = targetPos + polar(ang0, rIn);
            const sf::Vector2f out0 = targetPos + polar(ang0, rOut);
            const sf::Vector2f in1  = targetPos + polar(ang1, rIn);
            const sf::Vector2f out1 = targetPos + polar(ang1, rOut);
            const sf::Color c0(col.r, col.g, col.b, alphaAt(t0));
            const sf::Color c1(col.r, col.g, col.b, alphaAt(t1));
            const std::size_t b = static_cast<std::size_t>(i) * 6;
            fan[b + 0] = sf::Vertex{in0,  c0};
            fan[b + 1] = sf::Vertex{out0, c0};
            fan[b + 2] = sf::Vertex{out1, c1};
            fan[b + 3] = sf::Vertex{in0,  c0};
            fan[b + 4] = sf::Vertex{out1, c1};
            fan[b + 5] = sf::Vertex{in1,  c1};
        }
        window.draw(fan);
    };

    auto drawAngleLine = [&](float angleDeg) {
        const float rIn  = radius * kSectorInnerScale;
        const float rOut = radius * kSectorOuterScale;
        const float rad  = angleDeg * Const::PI / 180.f;
        const sf::Vector2f dir(std::cos(rad), std::sin(rad));
        sf::RectangleShape line(sf::Vector2f(rOut - rIn, thickness));
        line.setOrigin({0.f, thickness * 0.5f});
        line.setPosition(targetPos + dir * rIn);
        line.setRotation(sf::degrees(angleDeg));
        line.setFillColor(col);   // 与玩家 aimbox 四撇/指向线同透明度
        window.draw(line);
    };

    const float startDeg = heading - dirSign * (kSectorNarrowDeg * 0.5f);

    if (spanAbs < kSectorNarrowDeg)
        drawAngleLine(heading);                                                        // 角速度低：窄直线指向
    else
        drawSector(startDeg, spanAbs, kSectorAlphaStart, kSectorAlphaEnd);             // 渐变近程扇形

    if (m_showEndLine)
        drawAngleLine(m_brakeAngleDeg);
}


void levelTargetBox::setRegion(sf::Vector2f center, sf::Vector2f size) {
    targetPos  = center;
    m_halfSize = size * 0.5f;
}

void levelTargetBox::draw(sf::RenderTarget& window, float zoom,
                          const ShipEntity&, sf::Vector2f) {
    const sf::Color col = fade(Palette::LEVEL_TARGET, transparency);

    sf::Vector2f edgePos, dir;
    if (getOffScreenEdge(window.getView(), edgePos, dir, 20.f * zoom)) {
        drawEdgeMarker(window, edgePos, dir, col, zoom);
        return;
    }

    // ── ∟ 角标矩形 ──
    const float halfMax = std::max(m_halfSize.x, m_halfSize.y);
    const float halfPx  = (zoom > 0.f) ? (halfMax / zoom) : halfMax;
    const float armPx   = std::min(kRegionArmPx, halfPx * kRegionArmMaxRatio);
    drawRegionCorners(window, targetPos, m_halfSize.x, m_halfSize.y,
                      armPx * zoom, kRegionThickPx * zoom, col);

    const sf::Vector2f tip(targetPos.x, targetPos.y - m_halfSize.y - kArrowGapPx * zoom);
    sf::ConvexShape arrow(3);
    arrow.setPoint(0, sf::Vector2f(-kArrowHalfWPx * zoom, -kArrowHeightPx * zoom));  // 左上
    arrow.setPoint(1, sf::Vector2f( kArrowHalfWPx * zoom, -kArrowHeightPx * zoom));  // 右上
    arrow.setPoint(2, sf::Vector2f(0.f, 0.f));                                       // 尖端
    arrow.setPosition(tip);
    arrow.setFillColor(col);
    window.draw(arrow);
}

void MouseCrosshair::drawAt(sf::RenderWindow& window, float scale) {
    const sf::Vector2f p = window.mapPixelToCoords(sf::Mouse::getPosition(window));
    drawAtPixel(window, p, scale);
}

void MouseCrosshair::drawAtPixel(sf::RenderWindow& window, sf::Vector2f p, float scale) {
    const float thickness = 1.2f * scale;
    const float arm       = 9.f * scale;
    const float gap       = 5.f * scale;
    const sf::Color col   = Palette::alpha(Palette::PLAYER_BLUE, 205);

    sf::RectangleShape h({arm, thickness});
    h.setFillColor(col);
    h.setPosition({p.x - gap - arm, p.y - thickness * 0.5f});
    window.draw(h);
    h.setPosition({p.x + gap, p.y - thickness * 0.5f});
    window.draw(h);

    sf::RectangleShape v({thickness, arm});
    v.setFillColor(col);
    v.setPosition({p.x - thickness * 0.5f, p.y - gap - arm});
    window.draw(v);
    v.setPosition({p.x - thickness * 0.5f, p.y + gap});
    window.draw(v);

    sf::RectangleShape dot({thickness, thickness});
    dot.setFillColor(col);
    dot.setPosition({p.x - thickness * 0.5f, p.y - thickness * 0.5f});
    window.draw(dot);
}
