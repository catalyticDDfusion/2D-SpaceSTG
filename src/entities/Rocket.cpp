#include "Rocket.h"
#include <cmath>
#include <algorithm>

// ============================================================
// 构造
// ============================================================

Rocket::Rocket(sf::Vector2f pos, sf::Vector2f vel,
               float dryMass_kg, const Config& cfg)
    : Body(pos, vel, dryMass_kg, cfg.propellantMass_kg, 0.f)
    , m_config(cfg)
    , m_propellantMass_kg(cfg.propellantMass_kg)
{
}

// ============================================================
// 点火
// ============================================================

Rocket::ThrustResult Rocket::thrust(float dt, float throttle,
                                     sf::Vector2f direction) {
    ThrustResult res;

    if (m_propellantMass_kg <= 0.f || throttle <= 0.f || m_config.maxThrust_N <= 0.f)
        return res;

    // 归一化方向
    float len2 = direction.x * direction.x + direction.y * direction.y;
    if (len2 < 1e-12f) return res;
    sf::Vector2f dir = (std::abs(len2 - 1.f) < 1e-6f)
        ? direction
        : direction / std::sqrt(len2);

    // 推力大小
    float thrustN = calcThrustForce(throttle);
    if (thrustN <= 0.f) return res;

    // 质量流率
    float mdot = calcMassFlow(thrustN);
    float used = mdot * dt;

    // 限幅：不能消耗超过剩余推进剂
    if (used > m_propellantMass_kg) {
        used = m_propellantMass_kg;
        float actualMdot = used / dt;
        thrustN = actualMdot * m_config.exhaustVelocity_mps;
    }

    // 扣推进剂
    m_propellantMass_kg -= used;
    if (m_propellantMass_kg < 0.f) m_propellantMass_kg = 0.f;
    Body::setFuelMass(m_propellantMass_kg);

    // 施加力
    applyForce(dir * thrustN);

    res.thrustForce_N     = thrustN;
    res.massFlow_kgps     = mdot;
    res.propellantUsed_kg = used;
    res.active            = true;
    return res;
}

// ============================================================
// 可重写虚拟函数
// ============================================================

float Rocket::calcThrustForce(float throttle) const {
    return throttle * m_config.maxThrust_N;
}

float Rocket::calcMassFlow(float thrustForce) const {
    if (m_config.exhaustVelocity_mps <= 0.f) return 0.f;
    return thrustForce / m_config.exhaustVelocity_mps;
}

// ============================================================
// 查询
// ============================================================

float Rocket::getPropellantMass()  const { return m_propellantMass_kg; }
float Rocket::getMaxThrust()       const { return m_config.maxThrust_N; }
float Rocket::getExhaustVelocity() const { return m_config.exhaustVelocity_mps; }
