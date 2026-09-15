#include "Body.h"
#include "core/Constants.h"   // Const::PI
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

void Body::applyForceAt(sf::Vector2f force, sf::Vector2f worldPoint) {
    // 线运动：质心加速度 = F/M（position 即质心，与偏移无关）→ 直接按合力施力
    applyForce(force);

    // 力矩：τ = r × F，r = 作用点到质心(=position)的力臂
    sf::Vector2f r = worldPoint - position;
    applyTorque(r.x * force.y - r.y * force.x);   // 2D 叉积 τ_z = r×F
}

void Body::applyImpulse(sf::Vector2f impulse) {
    float m = getTotalMass();
    if (m > EPS)
        velocity += impulse / m;
}

void Body::applyImpulseAt(sf::Vector2f impulse, sf::Vector2f worldPoint) {
    // 线冲量：Δv = J/M（position 即质心）
    float m = getTotalMass();
    if (m > EPS)
        velocity += impulse / m;

    // 角冲量：Δω_z = (r×J)/I，r = 作用点到质心的力臂；angularVelocity 以 deg/s 存
    float I = getMomentOfInertia();
    if (I > EPS) {
        sf::Vector2f r = worldPoint - position;
        const float torqueImpulse = r.x * impulse.y - r.y * impulse.x;  // N·m·s
        angularVelocity += torqueImpulse / I * (180.f / Const::PI);
    }
}

// 船体原点（渲染/装甲枢轴）世界坐标 = position(质心) + rotate(−comLocal, angle+90)。
// ★ comLocal 由质量模型在【装甲本地系】算出（船头=-y，与 armor.SetRotation(angle+90) 一致），
//   故必须用 angle+90 旋转；用 angle 会差 90°，把船体侧向顶离质心 → 摄像机落到对称轴外。
sf::Vector2f Body::hullOrigin() const {
    const float rad = (angle + 90.f) * Const::PI / 180.f;
    const float c = std::cos(rad), s = std::sin(rad);
    return sf::Vector2f(position.x - m_comLocal.x * c + m_comLocal.y * s,
                        position.y - m_comLocal.x * s - m_comLocal.y * c);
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
