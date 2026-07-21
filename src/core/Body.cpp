#include "Body.h"
#include <cmath>

Body::Body(sf::Vector2f pos, sf::Vector2f vel, float dryM, float fuelM, float payloadM)
    : position(pos), velocity(vel), angle(0.f)
    , dryMass(dryM), fuelMass(fuelM), payloadMass(payloadM)
    , angularMode(AngularMode::None)
    , angularVelocity(0.f), angularAcc(0.f)
    , acc({0.f, 0.f})
{
    if (dryMass < EPS) dryMass = EPS;
    if (fuelMass < 0.f) fuelMass = 0.f;
    if (payloadMass < 0.f) payloadMass = 0.f;
}

// ============================================================
// 线运动
// ============================================================

void Body::applyForce(sf::Vector2f force) {
    float m = getTotalMass();
    if (m > EPS)
        acc += force / m;
}

void Body::applyImpulse(sf::Vector2f impulse) {
    float m = getTotalMass();
    if (m > EPS)
        velocity += impulse / m;
}

// ============================================================
// 角运动
// ============================================================

void Body::applyTorque(float torque) {
    float I = getMomentOfInertia();
    if (I > EPS)
        angularAcc += torque / I;
}

void Body::setAngle(float degrees) {
    if (angularMode == AngularMode::Direct) {
        angle = degrees;
    }
}

void Body::setAngularMode(AngularMode mode) {
    angularMode = mode;
    // 切换模式时清零相关累积量
    angularVelocity = 0.f;
    angularAcc = 0.f;
}

// ============================================================
// 质量
// ============================================================

void Body::setFuelMass(float m)     { fuelMass = (m < 0.f) ? 0.f : m; }
void Body::setPayloadMass(float m)   { payloadMass = (m < 0.f) ? 0.f : m; }
float Body::getTotalMass() const     { return dryMass + fuelMass + payloadMass; }

// ============================================================
// 运动积分
// ============================================================

void Body::update(float deltaTime) {
    // 角运动积分 (Simulated 模式)
    if (angularMode == AngularMode::Simulated) {
        angularVelocity += angularAcc * deltaTime;
        angle += angularVelocity * deltaTime;
    }

    // 线运动积分 (所有模式)
    velocity += acc * deltaTime;
    position += velocity * deltaTime;

    // 清零累加器——力只在当帧有效
    acc = {0.f, 0.f};
    angularAcc = 0.f;
}

// ============================================================
// 查询
// ============================================================

sf::Vector2f Body::getPosition() const          { return position; }
sf::Vector2f Body::getVelocity() const          { return velocity; }
sf::Vector2f Body::getAcceleration() const      { return acc; }
float Body::getAngle() const                    { return angle; }
float Body::getAngularVelocity() const          { return angularVelocity; }
float Body::getAngularAcceleration() const      { return angularAcc; }
AngularMode Body::getAngularMode() const        { return angularMode; }
float Body::getDryMass() const                  { return dryMass; }
float Body::getFuelMass() const                 { return fuelMass; }
float Body::getPayloadMass() const              { return payloadMass; }
