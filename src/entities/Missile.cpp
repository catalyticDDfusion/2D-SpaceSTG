#include "Missile.h"
#include "../entity/ShipPlayer.h"
#include "../entity/ShipEnemy.h"
#include "../world/effects.h"
#include "../world/AreaDamage.h"
#include "../system/armor/ArmorMaterial.h"  // ApplyDamageToPlate
#include "../system/weapon/warhead/NuclearWarhead.h"
#include "../world/music.h"
#include "../world/SimpleExhaustRenderer.h"
#include <cmath>

#include "../world/Nagv.h"

// 默认核战斗部 (10 kt TNT, 100 kg 等离子体质量)
static const NuclearWarhead s_defaultNuke(4.184e13f, 100.f);

// 稳定唯一 ID 计数器
unsigned long long Missile::s_nextId = 1;

// ============================================================
// 新构造：弹种 + 发射指令
// ============================================================
Missile::Missile(sf::Vector2f pos, sf::Vector2f vel, int ownerType,
                 Body* target,
                 const MissileAmmoType& ammo, const LaunchCommand& cmd)
    : Rocket(pos, vel,
             ammo.dryMass_kg + (ammo.warhead ? ammo.warhead->mass_kg : s_defaultNuke.mass_kg),
             Rocket::Config{
               .maxThrust_N         = ammo.thrust_N,
               .exhaustVelocity_mps = ammo.exhaustVelocity_mps,
               .propellantMass_kg   = ammo.propellantMass_kg
             })
    , ownerType(ownerType)
    , m_warhead(ammo.warhead ? ammo.warhead : &s_defaultNuke)
    , m_target(target)
    , m_guidance(cmd.guidance)
    , m_navGain(cmd.navGain)
    , m_fuze(cmd.fuze)
    , m_proxFuseDist(cmd.proxDist)
    , m_contactStandoff(cmd.contactStandoff)
    , m_aimPoint(cmd.aimPoint)
    , m_aimSource(cmd.aimSource)
    , m_isInterceptor(cmd.isInterceptor)
    , m_batchId(cmd.batchId)
    , m_bodyLength(ammo.bodyLength)
    , m_id(s_nextId++)
{
    shape.setRadius(1.0f);
    shape.setOrigin(sf::Vector2f(1.f, 1.f));
    shape.setFillColor(ammo.color);
    shape.setPosition(position);

    m_prevPos = pos;
    nagvF = rand() % 100 / 100.f * 0.4f + 0.2f;

    // ── 装甲：等腰三角形甲片 (尺寸来自弹种配置) ──
    float hl = ammo.bodyLength * 0.5f;  // 半长
    float hw = ammo.bodyWidth  * 0.5f;  // 半宽
    m_armor.AddLayer("MissileBody", ammo.bodyScheme, ammo.bodyThickness, 0.2f);
    m_armor.AddHullPlate(0, { 0.f, -hl }, {-hw, hl});   // 左刃
    m_armor.AddHullPlate(0, {-hw, hl}, { hw, hl});       // 后底
    m_armor.AddHullPlate(0, { hw, hl}, { 0.f, -hl});     // 右刃
    m_armor.SetPosition(position);
    m_armor.SetVelocity(velocity);
}

// ============================================================
// 更新
// ============================================================
void Missile::update(float deltaTime) {
    m_prevPos = position;
    sf::Vector2f targetPos(0.f, 0.f);
    sf::Vector2f targetVel(0.f, 0.f);
    bool hasTarget = false;

    if (m_target && !m_target->isDead()) {
        targetPos = m_target->getPosition();
        targetVel = m_target->getVelocity();
        hasTarget = true;
    }

    if (getPropellantMass() > 0.f) {
        sf::Vector2f thrustDir(0.f, 0.f);

        if (hasTarget) {
            thrustDir = missileAi(position, velocity, targetPos, targetVel, nagvF);
        } else {
            // ★ 驾束制导：每帧从动态源读取当前鼠标位置
            if (m_aimSource)
                m_aimPoint = *m_aimSource;
            if (m_aimPoint.x != 0.f || m_aimPoint.y != 0.f)
                thrustDir = mouseChase(position, m_aimPoint);
        }

        float dirLen2 = thrustDir.x * thrustDir.x + thrustDir.y * thrustDir.y;
        if (dirLen2 > 0.0001f) {
            auto result = thrust(deltaTime, 0.2f, thrustDir);

            if (result.active && m_exhaust) {
                sf::Vector2f dir = thrustDir / std::sqrt(dirLen2);
                SimpleExhaustState es;
                es.nozzlePos    = position - dir * 1.5f;
                es.direction    = -dir;
                es.length       = 3.f + 8.f * (result.thrustForce_N / getMaxThrust());
                es.halfAngleDeg = 60.f;
                es.opacity      = 0.8f;
                es.color        = (ownerType == 0) ? sf::Color::Yellow : sf::Color(255, 100, 80);
                es.active       = true;
                m_exhaust->submit(es);
            }
        }
    }

    if (getPropellantMass() <= 0.f) {
        selfDestructTimer += deltaTime;
    }

    // ── 拦截弹：目标已死 → 自毁倒计时 ──
    if (m_targetDied) {
        m_noTargetTimer += deltaTime;
        if (m_noTargetTimer > 3.f)
            m_destroyed = true;  // 目标死后 3s 自毁
    }

    // ── 拦截弹飞越目标判定 ──
    if (hasTarget && m_isInterceptor) {
        sf::Vector2f toTarget = targetPos - position;
        sf::Vector2f relVel   = velocity - targetVel;
        float dot = toTarget.x * relVel.x + toTarget.y * relVel.y;
        if (dot < 5.f) {  // 不再接近目标 → 废了
            m_wastedTimer += deltaTime;
            if (m_wastedTimer > 3.f)
                m_destroyed = true;  // 飞越目标，直接消失
        } else {
            m_wastedTimer = 0.f;
        }
    }

    // ── 导弹自旋：朝向飞行方向 ──
    float speed2 = velocity.x * velocity.x + velocity.y * velocity.y;
    if (speed2 > 1.f)
        angle = std::atan2(velocity.y, velocity.x) * 180.f / 3.1415926535f;

    Rocket::update(deltaTime);
    shape.setPosition(position);
    m_armor.SetPosition(position);
    m_armor.SetVelocity(velocity);
    m_armor.SetRotation(angle+90.f);
}

void Missile::draw(sf::RenderWindow& window) const {
    m_armor.Draw(window);
}

void Missile::takeDamage(float damage) {
    for (auto& plate : m_armor.GetPlates()) {
        if (!plate.IsDestroyed()) {
            if (ApplyDamageToPlate(plate, DamagePacket::Kinetic(damage, 0.f))) {
                destroy();  // 甲片被击穿 → 导弹摧毁 + 破片云
            }
            break;
        }
    }
}

// ============================================================
// destroy — 摧毁导弹（破片云）
// ============================================================
void Missile::destroy() {
    m_destroyed = true;
    if (m_particles) {
        float totalMass = getTotalMass();
        int count = static_cast<int>(std::sqrt(totalMass) * 2.f);
        if (count < 5)  count = 5;
        if (count > 200) count = 200;
        float speed = std::sqrt(velocity.x * velocity.x + velocity.y * velocity.y);
        m_particles->emit(
            position, velocity,
            sf::Vector2f(0.f, -1.f),
            360.f,
            speed * 0.3f, 50.f,
            count,
            0.8f, 0.3f,
            m_isInterceptor ? sf::Color(100, 200, 255) : sf::Color(255, 200, 80)
        );
    }
}

// ============================================================
// 引爆 — 委托给战斗部
// ============================================================
warHeadExplosion Missile::detonate(const std::vector<ArmorSystem*>& allTargets,
                                    std::list<Missile>& missiles) {
    m_destroyed = true;  // 弹头引爆，不另加粒子（防与爆炸特效干扰）

    if (!m_warhead) return warHeadExplosion(position, sf::Vector2f(0.f, 0.f), 0.f, 0.f);

    DetonationContext ctx{
        position, velocity * 0.1f,
        allTargets, missiles, ownerType
    };
    return m_warhead->detonate(ctx);
}

bool Missile::isDead() const {
    if (m_destroyed) return true;
    // 燃料耗尽后 5 秒自毁
    if (getPropellantMass() <= 0.f && selfDestructTimer >= 5.0f) return true;
    // 任意一片甲片被摧毁（子弹/尾焰命中）
    for (const auto& plate : m_armor.GetPlates()) {
        if (plate.IsDestroyed()) return true;
    }
    return false;
}

sf::FloatRect Missile::getBounds() const { return m_armor.GetAABB(); }

sf::FloatRect Missile::GetSweptAABB(float dt) const {
    // 半宽 = max(2×弹长, |vx*dt|)，即使导弹旋转也能兜住
    float halfExtent = m_bodyLength * 2.f;
    float halfW = std::max(halfExtent, std::abs(velocity.x * dt));
    float halfH = std::max(halfExtent, std::abs(velocity.y * dt));

    sf::Vector2f end = position + velocity * dt;
    float x0 = std::min(position.x, end.x) - halfW;
    float y0 = std::min(position.y, end.y) - halfH;
    float x1 = std::max(position.x, end.x) + halfW;
    float y1 = std::max(position.y, end.y) + halfH;
    return sf::FloatRect({x0, y0}, {x1 - x0, y1 - y0});
}

// ============================================================
// warHeadExplosion
// ============================================================
warHeadExplosion::warHeadExplosion(sf::Vector2f pos, sf::Vector2f vel, float maxRadius, float df)
    : position(pos), velocity(vel), damageFalloff(df), timer(0.f), maxTime(1.5f) {
    shape.setRadius(maxRadius);
    shape.setOrigin(sf::Vector2f(maxRadius, maxRadius));
    shape.setPosition(pos);
    shape.setFillColor(sf::Color(255, 255, 255, 255));
}

void warHeadExplosion::update(float deltaTime) {
    position += velocity * deltaTime;
    shape.setPosition(position);
    timer += deltaTime;
    if (timer < maxTime) {
        float alpha = 255.f * (1.f - timer / maxTime);
        shape.setFillColor(sf::Color(255, 255, 255, static_cast<unsigned char>(alpha)));
    }
}

void warHeadExplosion::draw(sf::RenderWindow& window) const {
    window.draw(shape);
}

bool warHeadExplosion::isDead() const {
    return timer >= maxTime;
}
