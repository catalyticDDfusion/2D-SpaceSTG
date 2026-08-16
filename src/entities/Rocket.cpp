#include "Rocket.h"
#include <cmath>
#include <algorithm>

// ============================================================
// 共享推进例程（唯一物理公式实现，Rocket 与挂载式推进器共用）
// ============================================================

ThrustResult ApplyRocketThrust(Body& body, float dt, float throttle,
                               sf::Vector2f direction,
                               float& propellant_kg,
                               float maxThrust_N, float exhaustVelocity_mps) {
    ThrustResult res;

    if (propellant_kg <= 0.f || throttle <= 0.f || maxThrust_N <= 0.f)
        return res;

    // 归一化方向
    float len2 = direction.x * direction.x + direction.y * direction.y;
    if (len2 < 1e-12f) return res;
    sf::Vector2f dir = (std::abs(len2 - 1.f) < 1e-6f)
        ? direction
        : direction / std::sqrt(len2);

    // 推力大小 = 油门 × 最大推力；质量流率 = F / Ve（火箭方程 F = ṁ·Ve）
    float thrustN = throttle * maxThrust_N;
    if (thrustN <= 0.f) return res;
    float mdot = (exhaustVelocity_mps > 0.f) ? thrustN / exhaustVelocity_mps : 0.f;
    float used = mdot * dt;

    // 限幅：不能消耗超过剩余推进剂
    if (used > propellant_kg) {
        used = propellant_kg;
        float actualMdot = used / dt;
        thrustN = actualMdot * exhaustVelocity_mps;
    }

    // 扣推进剂
    propellant_kg -= used;
    if (propellant_kg < 0.f) propellant_kg = 0.f;
    body.setFuelMass(propellant_kg);

    // 施加力
    body.applyForce(dir * thrustN);

    res.thrustForce_N     = thrustN;
    res.massFlow_kgps     = mdot;
    res.propellantUsed_kg = used;
    res.active            = true;
    return res;
}

// ============================================================
// Rocket
// ============================================================

Rocket::Rocket(sf::Vector2f pos, sf::Vector2f vel,
               float dryMass_kg, const Config& cfg)
    : Body(pos, vel, dryMass_kg, cfg.propellantMass_kg, 0.f)
    , m_config(cfg)
    , m_propellantMass_kg(cfg.propellantMass_kg)
{
}

ThrustResult Rocket::thrust(float dt, float throttle, sf::Vector2f direction) {
    return ApplyRocketThrust(*this, dt, throttle, direction,
                             m_propellantMass_kg,
                             m_config.maxThrust_N, m_config.exhaustVelocity_mps);
}

float Rocket::getPropellantMass()  const { return m_propellantMass_kg; }
float Rocket::getMaxThrust()       const { return m_config.maxThrust_N; }
float Rocket::getExhaustVelocity() const { return m_config.exhaustVelocity_mps; }
