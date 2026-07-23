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
{
    shape.setRadius(5.f);
    shape.setOrigin(sf::Vector2f(5.f, 5.f));
    shape.setFillColor(ammo.color);
    shape.setPosition(position);

    m_prevPos = pos;
    nagvF = rand() % 100 / 100.f * 0.4f + 0.2f;

    // ── 装甲：3 片等腰三角形 ──
    // 顶点: 弹头(0,-8), 左后(-3.5,6), 右后(3.5,6)
    m_armor.AddLayer("MissileBody", ammo.bodyScheme, ammo.bodyThickness);
    m_armor.AddHullPlate(0, { 0.f, -8.f }, {-3.5f, 6.f});  // 左刃
    m_armor.AddHullPlate(0, {-3.5f, 6.f}, { 3.5f, 6.f});   // 后底
    m_armor.AddHullPlate(0, { 3.5f, 6.f}, { 0.f, -8.f});   // 右刃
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
                es.nozzlePos    = position - dir * 5.f;
                es.direction    = -dir;
                es.length       = 10.f + 20.f * (result.thrustForce_N / getMaxThrust());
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

    Rocket::update(deltaTime);
    shape.setPosition(position);
    m_armor.SetPosition(position);
    m_armor.SetVelocity(velocity);
    m_armor.SetRotation(angle);
}

void Missile::draw(sf::RenderWindow& window) const {
    window.draw(shape);
}

void Missile::takeDamage(float damage) {
    // 对第一片未摧毁的甲片结算伤害
    for (auto& plate : m_armor.GetPlates()) {
        if (!plate.IsDestroyed()) {
            ApplyDamageToPlate(plate, DamagePacket::Kinetic(damage, 0.f));
            break;
        }
    }
    if (m_particles) {
        m_particles->emit(
            position, velocity,
            sf::Vector2f(0.f, -1.f),
            360.f,
            150.f, 100.f,
            static_cast<int>(std::min(2.f * damage, 500.f)),
            0.5f, 0.2f,
            sf::Color::Yellow
        );
    }
}

// ============================================================
// 引爆 — 委托给战斗部
// ============================================================
warHeadExplosion Missile::detonate(const std::vector<ArmorSystem*>& allTargets,
                                    std::list<Missile>& missiles) {
    takeDamage(9999.f);

    if (!m_warhead) return warHeadExplosion(position, sf::Vector2f(0.f, 0.f), 0.f, 0.f);

    DetonationContext ctx{
        position, velocity * 0.1f,
        allTargets, missiles, ownerType
    };
    return m_warhead->detonate(ctx);
}

bool Missile::isDead() const {
    // 燃料耗尽后 5 秒自毁
    if (getPropellantMass() <= 0.f && selfDestructTimer >= 5.0f) return true;
    // 任意一片甲片被摧毁
    for (const auto& plate : m_armor.GetPlates()) {
        if (plate.IsDestroyed()) return true;
    }
    return false;
}

sf::FloatRect Missile::getBounds() const { return shape.getGlobalBounds(); }

sf::FloatRect Missile::GetSweptAABB() const {
    float r = shape.getRadius();
    float x0 = std::min(m_prevPos.x, position.x) - r;
    float y0 = std::min(m_prevPos.y, position.y) - r;
    float x1 = std::max(m_prevPos.x, position.x) + r;
    float y1 = std::max(m_prevPos.y, position.y) + r;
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
