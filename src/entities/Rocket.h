#pragma once
#include "Body.h"
#include <SFML/System/Vector2.hpp>

// ============================================================
// Rocket — 推进物理基类（继承 Body）
// ============================================================
// 简化模型：化学/核热推进，推力 + 排气速度 + 推进剂消耗。
// 子类可重写 calcThrust / calcMassFlow 实现聚变、电推等。
// ============================================================

class Rocket : public Body {
public:
    // ---- 配置 ----
    struct Config {
        float maxThrust_N         = 0.f;   // 最大推力 (N)
        float exhaustVelocity_mps = 0.f;   // 排气速度 (m/s)，Isp = Ve/g₀
        float propellantMass_kg   = 0.f;   // 初始推进剂质量 (kg)
    };

    // ---- 推力结果 ----
    struct ThrustResult {
        float thrustForce_N     = 0.f;   // 本帧实际推力 (N)
        float massFlow_kgps     = 0.f;   // 质量流率 (kg/s)
        float propellantUsed_kg = 0.f;   // 本帧消耗 (kg)
        bool  active            = false; // 是否成功点火
    };

    // ---- 构造 ----
    Rocket(sf::Vector2f pos, sf::Vector2f vel,
           float dryMass_kg, const Config& cfg);

    // ---- 点火 ----
    // throttle ∈ [0, 1], direction 推力方向（会自动归一化）
    // 内部调用 applyForce，消耗推进剂，更新 Body::fuelMass
    virtual ThrustResult thrust(float dt, float throttle, sf::Vector2f direction);

    // ---- 查询 ----
    float getPropellantMass()    const;
    float getMaxThrust()         const;
    float getExhaustVelocity()   const;

    // ---- 可重写：子类自定义推力曲线 ----
    virtual float calcThrustForce(float throttle) const;
    virtual float calcMassFlow(float thrustForce) const;

protected:
    Config m_config;
    float  m_propellantMass_kg;   // 当前剩余推进剂
};
