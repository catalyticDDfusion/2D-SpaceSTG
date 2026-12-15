#include "Bullet.h"
#include "../world/Bloom.h"
#include <algorithm>

Bullet::Bullet(sf::Vector2f pos, sf::Vector2f vel, int id,
               const Material* projMat, float radius_m, float length_m,
               int ownerType, sf::Color color,
               float lifetime,
               const WarheadDef* warhead, float burstHeight_m, float fuseTime_s)
    : position(pos)
    , velocity(vel)
    , m_color(color)
    , m_material(projMat)
    , m_length(length_m)
    , m_radius(radius_m)
    // ★ 每米质量 = ρ·π·r²（长度取 1 m，复用 Material.h 的唯一质量公式）
    , m_massPerLength(CylinderMassKg(projMat->density, radius_m, 1.f))
    , Id(id), ownerType(ownerType)
    , mTime(lifetime)
    , m_warhead(warhead)
    , m_burstHeight(burstHeight_m)
    , m_fuseTimer(fuseTime_s)
{
    m_prevPos = position;
}

void Bullet::ApplyPenetration(float exitLength_m, float plateDensity, float newSpeed_mps) {
    // exitLength 是装甲材料等效长度，换算回弹丸材料长度
    float newLength = exitLength_m * plateDensity / m_material->density;
    if (newLength >= m_length) return;  // 打到孔, 不变
    m_length = newLength;

    // 冲塞弹性碰撞后的残余速度：方向不变，只改速率（碰撞结果，非外力）
    if (newSpeed_mps <= 0.f) { velocity = {0.f, 0.f}; return; }
    float sp = std::sqrt(velocity.x * velocity.x + velocity.y * velocity.y);
    if (sp > 1e-4f) velocity *= (newSpeed_mps / sp);
    else            velocity = {newSpeed_mps, 0.f};
}

// 首次把预填的世界坐标转成相对坐标；之后只换参考原点（旧段固定在观察者参考系）。
void Bullet::setTrailOrigin(sf::Vector2f ref, sf::Vector2f refVel) {
    if (!m_trailInit) {
        m_prevPos -= ref;
        m_trailInit = true;
        m_systemTrailStart = position - ref;
        m_systemTrailRelVel = velocity - refVel;
        m_systemTrailReady = true;
    }
    m_trailRef = ref;
}

void Bullet::Kill(sf::Vector2f deathWorldPos) {
    m_dying = true;
    pushPrevPos(position);
    position = deathWorldPos;
}

void Bullet::updateKinematics(float deltaTime) {
    // 位姿唯一写点（每 tick 末一次，晚于 render）：本帧的碰撞与绘制读同一份位姿。
    // 已定格：本 tick 末退休（下一 tick 物理阶段回收）。
    if (m_dying) {
        active = false;
        return;
    }
    if (m_systemTrailReady) m_systemTrailAge += deltaTime;
    pushPrevPos(position);
    position += velocity * deltaTime;
    mTime -= deltaTime;
    if (mTime <= 0.f) active = false;
}

void Bullet::addBloom(BloomRenderer& bloom, const sf::FloatRect& viewRect) const {
    if (!active) return;
    float base = (ownerType == 0) ? 2.0f : 0.7f;
    // 寿命末尾 <1s 线性淡出（乘性，适配任意初始亮度）。
    base *= std::clamp(mTime / 1.f, 0.f, 1.f);
    if (base <= 0.01f) return;

    // 单段：头(当前位置)最亮，尾(上一 tick 位置)归零。
    const float headLevel = std::min(base, 1.f);   // 头饱和保护, 保留渐变
    const sf::Vector2f pts[2] = {
        position,
        m_prevPos + m_trailRef,   // 相对偏移 → 世界坐标
    };
    const std::uint8_t alpha[2] = {
        static_cast<std::uint8_t>(255.f * headLevel),
        0
    };

    // 全部在视口外才剔除。
    const float minX = std::min(pts[0].x, pts[1].x);
    const float maxX = std::max(pts[0].x, pts[1].x);
    const float minY = std::min(pts[0].y, pts[1].y);
    const float maxY = std::max(pts[0].y, pts[1].y);
    if (maxX < viewRect.position.x ||
        minX > viewRect.position.x + viewRect.size.x ||
        maxY < viewRect.position.y ||
        minY > viewRect.position.y + viewRect.size.y)
        return;

    bloom.addBatchedRibbon(pts, alpha, m_color, m_radius);   // 曳光半宽 = 弹丸半径
}
