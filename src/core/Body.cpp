#include "Body.h"
#include "core/Constants.h"   // Const::PI
#include <cmath>

Body::Body(sf::Vector2f pos, sf::Vector2f vel, float dryM, float fuelM)
    : position(pos), velocity(vel), angle(0.f)
    , dryMass(dryM), fuelMass(fuelM)
    , angularMode(AngularMode::None)
    , angularVelocity(0.f), angularAcc(0.f)
    , acc({0.f, 0.f})
{
    if (dryMass < EPS) dryMass = EPS;
    if (fuelMass < 0.f) fuelMass = 0.f;
}

// ============================================================
// 线运动
// ============================================================

void Body::applyForce(sf::Vector2f force) {
    float m = getTotalMass();
    if (m > EPS)
        acc += force / m;
}

void Body::applyForceAt(sf::Vector2f force, sf::Vector2f worldPoint) {
    applyForce(force);

    sf::Vector2f r = worldPoint - position;
    applyTorque(r.x * force.y - r.y * force.x);
}

void Body::applyImpulseAt(sf::Vector2f impulse, sf::Vector2f worldPoint) {
    float m = getTotalMass();
    if (m > EPS)
        velocity += impulse / m;

    float I = getMomentOfInertia();
    if (I > EPS) {
        sf::Vector2f r = worldPoint - position;
        const float torqueImpulse = r.x * impulse.y - r.y * impulse.x;  // N·m·s
        angularVelocity += torqueImpulse / I * (180.f / Const::PI);
    }
}

// ★ comLocal 由质量模型在【装甲本地系】算出（船头=-y，与 armor.SetRotation(angle+90) 一致），
//   故必须用 angle+90 旋转；用 angle 会差 90°，把船体侧向顶离质心 → 摄像机落到对称轴外。
sf::Vector2f Body::hullOrigin() const {
    const float rad = (angle + 90.f) * Const::PI / 180.f;
    const float c = std::cos(rad), s = std::sin(rad);
    return sf::Vector2f(position.x - m_comLocal.x * c + m_comLocal.y * s,
                        position.y - m_comLocal.x * s - m_comLocal.y * c);
}


// torque = 真力矩 (N·m)；angularAcc/angularVelocity 全以【度】存 ⇒ 必须 ×180/π（漏掉小 57.3 倍）。
void Body::applyTorque(float torque) {
    float I = getMomentOfInertia();
    if (I > EPS)
        angularAcc += torque / I * (180.f / Const::PI);
}

void Body::setAngularMode(AngularMode mode) {
    angularMode = mode;
    angularVelocity = 0.f;
    angularAcc = 0.f;
}


void Body::setFuelMass(float m) { fuelMass = (m < 0.f) ? 0.f : m; }
float Body::getTotalMass() const { return dryMass + fuelMass; }


void Body::commitStep(float deltaTime) {
    if (angularMode == AngularMode::Simulated) {
        angularVelocity += angularAcc * deltaTime;
        angle += angularVelocity * deltaTime;
    }

    velocity += acc * deltaTime;
    position += velocity * deltaTime;

    acc = {0.f, 0.f};
    angularAcc = 0.f;
}


sf::Vector2f Body::getPosition() const { return position; }
sf::Vector2f Body::getVelocity() const { return velocity; }
float Body::getAngle() const           { return angle; }
