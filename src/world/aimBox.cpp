#include "aimBox.h"
#include "core/Constants.h"   // Const::PI
#include "../core/Palette.h"   // 配色真源
#include "../core/Body.h"
#include "../entity/ShipEntity.h"
#include "../entity/ShipEnemy.h"
#include "../entities/Missile.h"
#include "Nagv.h"
#include <cmath>
#include <algorithm>
#include <limits>
#include <SFML/Graphics.hpp>

// 配色：一律走 core/Palette.h（唯一真源）—— 阵营 / 威胁处置 / 中性色都在那里，
//   本文件不再写字面量（也不在此列色值，避免与真源脱节）。
// ============================================================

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

// ============================================================
// hitTest — 屏幕空间命中检测（30px 固定半径，与缩放无关）
// ============================================================

Body* AimBox::hitTest(sf::Vector2i screenPos) const {
    for (const auto& [body, sp] : m_hitCache) {
        float dx = static_cast<float>(screenPos.x) - sp.x;
        float dy = static_cast<float>(screenPos.y) - sp.y;
        if (dx * dx + dy * dy < 30.f * 30.f) return body;
    }
    return nullptr;
}

// ============================================================
// 共享绘制工具（匿名命名空间）—— 一次实现，各框复用，去重
// ============================================================

namespace {

// ── 关卡目标空域的显示常量（全部是【屏幕像素】，绘制时乘 zoom 折算成世界尺寸）──
// 角标臂长另设比例上限：缩到很小时矩形只有几十像素，等长臂会让四角糊成一团。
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
// ★ 长度只影响箭头视觉，不影响预瞄框位置——框取的是直线交点。调箭头长短只改这个数。
constexpr float kRelVelArrowTime = 0.2f;

// ── 预瞄标记的显示范围 ──
// 鼠标到目标框 AABB 的距离（屏幕像素）超过此值 → 不画提前量标记。
// 避免弹多时满屏预瞄三角；鼠标靠近哪个目标就看哪个的预瞄。
constexpr float kLeadNearAabbPx = 60.f;

// ── 非威胁敌弹的弱化 ──
// 不在玩家威胁名单（ThreatMark::None）的敌方导弹：主三角缩到一半、线宽 75% —— 降噪，
// 让"被火控盯上"的那些弹更跳出来。（基准 = enemyMissileAimBox 的 host 半径 10px / 线宽 2px）
constexpr float kNonThreatScale      = 0.5f;
constexpr float kNonThreatThickScale = 0.75f;

// ── 同色不叠色混合（黄/青两组各用一次，配合离屏 RT）──
// 用 max 方程：dst = max(src, dst)。写进【清成全透明的离屏 RT】时，同色重叠像素的
//   color/alpha 都取 max → 不再累加；透明填充(max(dst,0)=dst)也不会擦掉已有内容。
//   单张效果与普通 alpha 混合等价（RT 记为 (C, a)，贴回时按 a 只混一次）。
const sf::BlendMode kNoStackBlend(
    sf::BlendMode::Factor::One, sf::BlendMode::Factor::One, sf::BlendMode::Equation::Max,
    sf::BlendMode::Factor::One, sf::BlendMode::Factor::One, sf::BlendMode::Equation::Max);

// ★ 临时任务：敌方来袭弹的处置配色（按 ThreatMark 选基础色，再走 fade 统一淡化）。
//   黄(现状)=没人管 / 橙=已被判为威胁 / 紫=进了近防炮射程 /
//   青=已派拦截弹 / 品红=近防炮当前目标（最紧迫）。
//   未来重写时连 ThreatMark 一起删。
sf::Color threatMarkColor(ThreatMark m) {
    switch (m) {
        case ThreatMark::Tracked:       return Palette::alpha(Palette::THREAT_TRACKED, 196);        // 橙
        case ThreatMark::CiwsCandidate: return Palette::alpha(Palette::THREAT_CIWS_CANDIDATE, 196); // 紫
        case ThreatMark::Intercepted:   return Palette::alpha(Palette::THREAT_INTERCEPTED, 196);    // 青
        case ThreatMark::CiwsTarget:    return Palette::alpha(Palette::THREAT_CIWS_TARGET, 255);    // 品红
        case ThreatMark::None: default: return Palette::alpha(Palette::ENEMY_MISSILE, 128);         // 黄(现状)
    }
}

// ── 命中提前量 ──
// 预瞄框位置 = 瞄准射线(玩家位置 + aimDir) ∩ 相对速度直线(目标位置 + Vrel)。
//   Vrel = 目标速度 − 玩家速度；只要落在【直线】上即可，不要求碰到箭头线段。
struct Lead { sf::Vector2f pos; float angleDeg = 0.f; bool valid = false; };

Lead computeLead(const ShipEntity& player, sf::Vector2f tPos, sf::Vector2f tVel) {
    Lead L;
    sf::Vector2f aimDir = perpPropUnitVector(
        player.getPosition(), player.getVelocity(), tPos, tVel, player.getBulletSpeed());
    if (aimDir.x == 0.f && aimDir.y == 0.f) return L;
    L.angleDeg = std::atan2(aimDir.y, aimDir.x) * 180.f / Const::PI;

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

// ── 空心正多边形连续描边（sides=4 菱形 ◆, sides=3 等边三角）──
// rotDeg 控制首顶点朝向（-90=顶点朝上）。radius=质心到顶点(屏内、缩放开前单位)。
void drawHollowPoly(sf::RenderTarget& w, sf::Vector2f center, int sides,
                    float radius, float rotDeg, sf::Color color, float zoom, float thickness,
                    const sf::RenderStates& rs = {}) {
    sf::ConvexShape p;
    p.setPointCount(sides);
    for (int i = 0; i < sides; ++i) {
        float a = (rotDeg + i * 360.f / sides) * Const::PI / 180.f;
        p.setPoint(i, sf::Vector2f(std::cos(a), std::sin(a)) * (radius * zoom));
    }
    p.setPosition(center);
    p.setFillColor(sf::Color::Transparent);
    p.setOutlineColor(color);
    p.setOutlineThickness(thickness * zoom);
    w.draw(p, rs);
}

// ── 空心 120° Y（三撇 90/210/330）：玩家导弹 ──
void drawHollowY(sf::RenderTarget& w, sf::Vector2f center, sf::Color color, float zoom,
                 float thickness, float length, float innerGap) {
    float angles[3] = {90.f, 210.f, 330.f};
    for (int i = 0; i < 3; ++i) {
        float a = angles[i] * Const::PI / 180.f;
        sf::RectangleShape r(sf::Vector2f(length * zoom, thickness * zoom));
        r.setOrigin(sf::Vector2f(0.f, thickness * zoom / 2.f));
        r.setPosition(center + sf::Vector2f(std::cos(a), std::sin(a)) * (innerGap * zoom));
        r.setRotation(sf::degrees(angles[i]));
        r.setFillColor(color);
        w.draw(r);
    }
}

// ── 屏外边缘标记（小矩形箭头，指向屏外目标方向）──
void drawEdgeMarker(sf::RenderTarget& w, sf::Vector2f edgePos, sf::Vector2f dir,
                    sf::Color color, float zoom, const sf::RenderStates& rs = {}) {
    sf::RectangleShape r(sf::Vector2f(18.f * zoom, 9.f * zoom));
    r.setOrigin(sf::Vector2f(9.f * zoom, 4.5f * zoom));
    r.setPosition(edgePos);
    r.setFillColor(color);
    r.setRotation(sf::degrees(std::atan2(dir.y, dir.x) * 180.f / Const::PI));
    w.draw(r, rs);
}

// ── ∟ 角标矩形（四角各两条互相垂直的短线，由角点【朝内】延伸）──
// 只画角、不画完整边
void drawRegionCorners(sf::RenderTarget& w, sf::Vector2f center,
                       float halfW, float halfH, float len, float thickness,
                       sf::Color color) {
    // ★ 竖臂余段长度 = armLen - thickness，必须非负：缩得很小时臂长会被压到笔画粗
    //   以下（见调用方的臂长上限），那时竖臂会朝【反方向】长到矩形外面去。
    //   兜一层，最坏退化成角上的一个小块。
    const float armLen = std::max(len, thickness);

    for (int sx = -1; sx <= 1; sx += 2) {
        for (int sy = -1; sy <= 1; sy += 2) {
            const float cx = center.x + static_cast<float>(sx) * halfW;
            const float cy = center.y + static_cast<float>(sy) * halfH;
            // 朝矩形内部的方向（±1）：左侧角(sx=-1)的内部在 +x，故取反号
            const float inX = -static_cast<float>(sx);
            const float inY = -static_cast<float>(sy);

            // ── 横臂：x 覆盖 [角点, 角点 + armLen]，y 覆盖 [角点, 角点 + thickness] ──
            // 角上的方块归横臂所有；min/max 用来收拾 inX/inY 的符号，
            // 免得四个象限各写一遍（正好压在角点上的那侧是 0 宽，无需特判）。
            const float hx0 = std::min(cx, cx + inX * armLen);
            const float hx1 = std::max(cx, cx + inX * armLen);
            const float hy0 = std::min(cy, cy + inY * thickness);
            const float hy1 = std::max(cy, cy + inY * thickness);
            sf::RectangleShape hArm(sf::Vector2f(hx1 - hx0, hy1 - hy0));
            hArm.setPosition(sf::Vector2f(hx0, hy0));
            hArm.setFillColor(color);
            w.draw(hArm);

            // ── 竖臂余段：x 仍只占 thickness 宽，y 从 thickness 之后才开始 ──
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

// 屏内态统一编排：主框(空心多边形) + 相对速度箭头 + 命中提前量(宿主同形，略小)
// ★ showArrow=false：组内成员不画逐个箭头（箭头改由组框在组中心画一次）。
// ★ 提前量标记只在鼠标靠近目标框（AABB 距离 ≤ kLeadNearAabbPx）时才画。
void drawHostAndLead(sf::RenderTarget& w, float zoom, const ShipEntity& player,
                     sf::Vector2f targetPos, sf::Vector2f targetVel,
                     sf::Color col,
                     int hostSides, float hostRadius, float hostRot, float hostThick,
                     int leadSides, float leadRadius, float leadThick,
                     bool showArrow = true,
                     sf::Vector2f mouseWorldPos = {},
                     const sf::RenderStates& rs = {}) {
    drawHollowPoly(w, targetPos, hostSides, hostRadius, hostRot, col, zoom, hostThick, rs);

    // 相对速度箭头：自目标位置指向 Vrel(=目标−玩家)，长度 k·|Vrel|（固定屏幕像素）
    sf::Vector2f relVel = targetVel - player.getVelocity();
    float relSpeed = std::sqrt(relVel.x * relVel.x + relVel.y * relVel.y);
    if (showArrow && relSpeed > 1e-4f) {
        drawRelVelArrow(w, targetPos, relVel / relSpeed,
                        kRelVelArrowTime * relSpeed, col, zoom, rs);
    }

    // 鼠标到宿主框 AABB 的距离（世界单位，宿主框半长 = hostRadius×zoom）：
    //   框外取到边界的距离，框内为 0；免 sqrt（比平方）。
    const float halfW = hostRadius * zoom;
    const float dx = std::max(std::abs(mouseWorldPos.x - targetPos.x) - halfW, 0.f);
    const float dy = std::max(std::abs(mouseWorldPos.y - targetPos.y) - halfW, 0.f);
    const float nearPx = kLeadNearAabbPx * zoom;   // 屏幕像素 → 世界
    const bool  leadNear = (dx * dx + dy * dy) <= nearPx * nearPx;

    Lead L = computeLead(player, targetPos, targetVel);
    if (L.valid && leadNear) {
        // 三角提前量指向逼近方向；菱形(旋转对称)不转，纯标点
        drawHollowPoly(w, L.pos, leadSides, leadRadius,
                       (leadSides == 3) ? L.angleDeg : 0.f, col, zoom, leadThick, rs);
    }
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

// ============================================================
// enemyAimBox — 敌舰：空心菱形(红) + 提前量(小菱形)
// ============================================================

void enemyAimBox::draw(sf::RenderTarget& window, float zoom,
                        const ShipEntity& player, sf::Vector2f mouseWorldPos) {
    sf::Vector2f edgePos, dir;
    const sf::Color col = fade(Palette::ENEMY_RED, transparency);

    if (getOffScreenEdge(window.getView(), edgePos, dir, 20.f * zoom)) {
        drawEdgeMarker(window, edgePos, dir, col, zoom);
    } else {
        drawHostAndLead(window, zoom, player, targetPos, targetVel,
                        col,
                        /*host*/4, 18.f, 0.f, 5.f,   // 与玩家准心同厚
                        /*lead*/4, 9.f,  2.f,        // 预瞄保持细
                        /*showArrow*/true, mouseWorldPos);
    }
}

// ============================================================
// enemyMissileAimBox — 敌导弹：空心等边三角(黄) + 提前量(小三角, 指向逼近)
// ============================================================

void enemyMissileAimBox::draw(sf::RenderTarget& window, float zoom,
                          const ShipEntity& player, sf::Vector2f mouseWorldPos) {
    sf::Vector2f edgePos, dir;
    // ★ 临时任务：颜色随处置状态变（见 threatMarkColor / ThreatMark）
    const sf::Color col = fade(threatMarkColor(m_threatMark), transparency);

    // 组渲染（离屏 RT）：用 max 混合，使同色重叠不叠 alpha
    sf::RenderStates rs;
    if (m_noStack) rs.blendMode = kNoStackBlend;

    if (getOffScreenEdge(window.getView(), edgePos, dir, 20.f * zoom)) {
        drawEdgeMarker(window, edgePos, dir, col, zoom, rs);
    } else {
        // ★ 非威胁弹（不在玩家威胁名单）→ 弱化：三角半径 ×0.5、线宽 ×0.75
        const bool  nonThreat = (m_threatMark == ThreatMark::None);
        const float hostR = 10.f * (nonThreat ? kNonThreatScale : 1.f);
        const float hostT =  2.f * (nonThreat ? kNonThreatThickScale : 1.f);
        drawHostAndLead(window, zoom, player, targetPos, targetVel,
                        col,
                        /*host*/3, hostR, -90.f, hostT, // 与玩家准心同厚；顶点朝上
                        /*lead*/3, 6.f,        1.f,     // 预瞄保持细
                        m_showRelVelArrow, mouseWorldPos, rs);
    }
}

// ============================================================
// missileGroupBox — 导弹分组框：中性色空心矩形 + 组中心相对速度箭头
// ============================================================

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

    // 组中心相对速度箭头（组内成员的箭头已由 drawHostAndLead 关闭）
    sf::Vector2f relVel = targetVel - player.getVelocity();
    float relSpeed = std::sqrt(relVel.x * relVel.x + relVel.y * relVel.y);
    if (relSpeed > 1e-4f) {
        drawRelVelArrow(window, targetPos, relVel / relSpeed,
                        kRelVelArrowTime * relSpeed, col, zoom);
    }
}

// ============================================================
// debrisBox — 残骸：空心白色菱形(白)。敌舰死亡→残骸(ownerType −1)仍留在
//   m_enemies 永久渲染; 用白菱形替代敌红菱形 → 标识"可继续击毁的中立残骸"。
//   rotDeg=0 令顶点落在 0/90/180/270° → 白色菱形(方块旋转 45°)。
// ============================================================

void debrisBox::draw(sf::RenderTarget& window, float zoom,
                     const ShipEntity& player, sf::Vector2f) {
    sf::Vector2f edgePos, dir;
    const sf::Color col = fade(Palette::WRECK, transparency);

    if (getOffScreenEdge(window.getView(), edgePos, dir, 20.f * zoom)) {
        drawEdgeMarker(window, edgePos, dir, col, zoom);
    } else {
        drawHollowPoly(window, targetPos, /*sides*/4, /*radius*/20.f,
                       /*rotDeg*/0.f, col, zoom, /*thickness*/5.f);  // 与玩家准心同厚
    }
}

// ============================================================
// playerMissileBox — 玩家自己的导弹：空心 120° Y(绿)
//   （友方弹无提前量）
// ============================================================

namespace {
constexpr float kPlayerMissileScale      = 0.5f;   // 玩家导弹 Y 框：臂长 / 内隙
constexpr float kPlayerMissileThickScale = 0.75f;  // 线宽
}  // namespace

void playerMissileBox::draw(sf::RenderTarget& window, float zoom,
                            const ShipEntity& player, sf::Vector2f) {
    sf::Vector2f edgePos, dir;
    const sf::Color col = fade(Palette::ALLY_MISSILE, transparency);

    if (getOffScreenEdge(window.getView(), edgePos, dir, 20.f * zoom)) {
        drawEdgeMarker(window, edgePos, dir, col, zoom);
    } else {
        drawHollowY(window, targetPos, col, zoom,
                    5.f  * kPlayerMissileThickScale,   // 线宽 75%
                    14.f * kPlayerMissileScale,        // 臂长 1/2
                    10.f * kPlayerMissileScale);       // 内隙 1/2
    }
}

namespace {
// ── 预测刹车可视化（playerBox 专用）──
constexpr int   kSectorSegs       = 24;      // 扇形角度分段数
constexpr float kSectorNarrowDeg  = 4.f;     // 窄扇形宽度（指向指示 / 终点棒共用），alpha 不衰减
constexpr float kSectorInnerScale = 1.f;     // 内径 = 指向线起点(radius)
constexpr float kSectorOuterScale = 2.f;     // 外径 = 指向线末端(2×radius)
constexpr int   kSectorAlphaStart = 255;     // 渐变起点 alpha（满）
constexpr int   kSectorAlphaEnd   = 64;      // 渐变终点 alpha（≈25%）
}  // namespace

// ============================================================
// playerBox — 玩家本体：空心十字 + 鼠标指向线 + 预测刹车扇形（维持现色）
// ============================================================

void playerBox::draw(sf::RenderTarget& window, float zoom,
                  const ShipEntity& player, sf::Vector2f mouseWorldPos) {
    const sf::Color col = fade(Palette::PLAYER_BLUE, transparency);
    float radius = 30.f * zoom;
    float thickness = 5.f * zoom;
    float length = 20.f * zoom;

    // 空心X框（四撇 45°/135°/225°/315°，十字风格）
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
    //   alpha 由满线性衰减到 25%。
    //   ★ 张开角 < 4° → 用固定 4° 的窄扇形、alpha 恒定 255 —— 它同时充当【船头指向】指示，
    //     故无任何缩放门控（恒定可见，静止时也不消失）。
    //   ★ 终点棒也是同一根 4° 窄扇形（恒定 255），落在真实刹车角。
    //   角度约定与 getAngle() 一致：0° = +x，顺时针（屏幕 y 向下），故直接用，不翻转 y。
    const float heading = player.getAngle();
    // 方向 = 有符号张开角的符号（渲染侧从 ω 推出）。不再用 brakeAngle−heading 反推：
    //   那个差里混了"快照角度 vs 本帧角度"的 ω·dt 偏移，会反向。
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

    //   起点统一"往回"半个窄扇形宽（2°）：窄扇形便【对称】跨在船头两侧。
    //   ★ ω 在 0 附近抖动时 dirSign 会翻号；起点若钉死在船头，窄扇形会左右甩 4°（跳动）。
    //   ★ 两支共用同一回退量 ⇒ 跨 4° 阈值时几何连续（起点同为 h∓2°，终点同落 h±2°）。
    const float startDeg = heading - dirSign * (kSectorNarrowDeg * 0.5f);

    if (spanAbs < kSectorNarrowDeg)
        drawSector(startDeg, kSectorNarrowDeg, kSectorAlphaStart, kSectorAlphaStart);  // 窄扇形（对称，兼作指向）
    else
        drawSector(startDeg, spanAbs, kSectorAlphaStart, kSectorAlphaEnd);             // 渐变近程扇形

    // 终点棒：仅当 1 s 内转不到终点时才画（转得到 → 扇形已覆盖终点，再画是重复）
    if (m_showEndLine)
        drawSector(m_brakeAngleDeg, kSectorNarrowDeg, kSectorAlphaStart, kSectorAlphaStart);
}

// ============================================================
// drawLockMarker — 锁定目标标记（静态倒三角，无动画）
// ============================================================

void enemyAimBox::drawLockMarker(sf::RenderTarget& window, float zoom) const {
    float size      = 16.f * zoom;
    float thickness = 3.5f * zoom;
    float yBase     = targetPos.y - 38.f * zoom;
    float alpha     = 0.5f;
    sf::Color color = Palette::alpha(Palette::LOCK_MARKER, static_cast<uint8_t>(255 * alpha));

    // 倒三角 ▼: 尖端在下，开口在上
    // 左翼
    {
        float angle = -60.f;
        float len   = size;
        sf::RectangleShape line(sf::Vector2f(len, thickness));
        line.setOrigin(sf::Vector2f(0, thickness / 2.f));
        line.setPosition(sf::Vector2f(targetPos.x, yBase));
        line.setRotation(sf::degrees(angle));
        line.setFillColor(color);
        window.draw(line);
    }
    // 右翼
    {
        float angle = 60.f;
        float len   = size;
        sf::RectangleShape line(sf::Vector2f(len, thickness));
        line.setOrigin(sf::Vector2f(len, thickness / 2.f));
        line.setPosition(sf::Vector2f(targetPos.x, yBase));
        line.setRotation(sf::degrees(angle));
        line.setFillColor(color);
        window.draw(line);
    }
}

// ============================================================
// levelTargetBox — 关卡目标空域：∟ 角标矩形 + 固定屏幕尺寸的 ↓ 指示箭头
// ============================================================

void levelTargetBox::setRegion(sf::Vector2f center, sf::Vector2f size) {
    // 不走 AimBox::update：目标空域没有速度、没有 owner，也不需要进命中缓存。
    // 长宽在这里一次性折成半长宽，绘制侧不必反复 × 0.5。
    targetPos  = center;
    m_halfSize = size * 0.5f;
}

void levelTargetBox::draw(sf::RenderTarget& window, float zoom,
                          const ShipEntity&, sf::Vector2f) {
    const sf::Color col = fade(Palette::LEVEL_TARGET, transparency);

    // 空域中心在屏外 → 退回家族通用的边缘标记。
    // （矩形可能有个角还露在屏内，但不值得为这点精度再写一路判定。）
    sf::Vector2f edgePos, dir;
    if (getOffScreenEdge(window.getView(), edgePos, dir, 20.f * zoom)) {
        drawEdgeMarker(window, edgePos, dir, col, zoom);
        return;
    }

    // ── ∟ 角标矩形 ──
    // 臂长上限：矩形【较长】那半边长的屏幕像素 = 世界半长 / zoom（视图宽 = 窗口像素 ×
    // zoom，故 1 世界单位 = 1/zoom 像素）。缩得很小时臂跟着缩短，否则四角的臂会长过
    // 矩形本身、糊成一团。
    const float halfMax = std::max(m_halfSize.x, m_halfSize.y);
    const float halfPx  = (zoom > 0.f) ? (halfMax / zoom) : halfMax;
    const float armPx   = std::min(kRegionArmPx, halfPx * kRegionArmMaxRatio);
    drawRegionCorners(window, targetPos, m_halfSize.x, m_halfSize.y,
                      armPx * zoom, kRegionThickPx * zoom, col);

    // ── ↓ 指示箭头：悬在矩形上边之上，尖端朝下指着空域 ──
    // 位置同样按屏幕像素折算：从矩形上边再往上让 kArrowGapPx 个像素。
    const sf::Vector2f tip(targetPos.x, targetPos.y - m_halfSize.y - kArrowGapPx * zoom);
    sf::ConvexShape arrow(3);
    arrow.setPoint(0, sf::Vector2f(-kArrowHalfWPx * zoom, -kArrowHeightPx * zoom));  // 左上
    arrow.setPoint(1, sf::Vector2f( kArrowHalfWPx * zoom, -kArrowHeightPx * zoom));  // 右上
    arrow.setPoint(2, sf::Vector2f(0.f, 0.f));                                       // 尖端
    arrow.setPosition(tip);
    arrow.setFillColor(col);
    window.draw(arrow);
}

// 鼠标十字指示器（游戏内和菜单共用）：细四笔画 + 中心点（2026-10 单色重做）
void MouseCrosshair::drawAt(sf::RenderWindow& window, float scale) {
    const sf::Vector2f p = window.mapPixelToCoords(sf::Mouse::getPosition(window));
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
