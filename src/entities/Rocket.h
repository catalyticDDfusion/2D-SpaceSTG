#pragma once
#include "Body.h"
#include <SFML/System/Vector2.hpp>

// ============================================================
// Rocket — 化学/核热推进实体基类（继承 Body）
// ============================================================
// 简化模型：推力 + 排气速度 + 推进剂消耗（F = ṁ·Ve）。
// 只供"本身就是火箭"的实体继承（导弹、未来火箭弹等极简类）。
// ★ 舰船（ShipPlayer/ShipEnemy）不继承本类：它的推进剂在 FluidSystem 里，
//   由子类自行从储罐抽取后按同一条火箭方程 F = ṁ·Ve 施力 —— 公式一致，
//   但"剩余推进剂"的载体不同（float ↔ FluidSystem），故不走本函数。
// ============================================================

// ── 共享推进例程（Rocket 系列自持推进剂用）──
// 对任意 Body 施加化学/核热火箭推力：
//   thrustN = throttle × maxThrust_N
//   mdot    = thrustN / Ve
//   推进剂不足时: used = 剩余, F = (used/dt)·Ve（限幅）
// propellant_kg 为 in/out 剩余推进剂；更新后同步 Body::fuelMass。
// 返回本帧推力结果。← 本函数唯一的调用者是 Rocket::thrust（舰船走自己的推进系统）。
struct ThrustResult {
    float thrustForce_N     = 0.f;   // 本帧实际推力 (N)
    float massFlow_kgps     = 0.f;   // 质量流率 (kg/s)
    float propellantUsed_kg = 0.f;   // 本帧消耗 (kg)
    bool  active            = false; // 是否成功点火
};

ThrustResult ApplyRocketThrust(Body& body, float dt, float throttle,
                               sf::Vector2f direction,
                               float& propellant_kg,
                               float maxThrust_N, float exhaustVelocity_mps);

class Rocket : public Body {
public:
    // ---- 配置 ----
    struct Config {
        float maxThrust_N         = 0.f;   // 最大推力 (N)
        float exhaustVelocity_mps = 0.f;   // 排气速度 (m/s)，Isp = Ve/g₀
        float propellantMass_kg   = 0.f;   // 初始推进剂质量 (kg)
    };

    // ---- 构造 ----
    Rocket(sf::Vector2f pos, sf::Vector2f vel,
           float dryMass_kg, const Config& cfg);

    // ---- 点火 ----
    // throttle ∈ [0, 1], direction 推力方向（会自动归一化）
    // 内部委托 ApplyRocketThrust，消耗推进剂并更新 Body::fuelMass
    ThrustResult thrust(float dt, float throttle, sf::Vector2f direction);

    // ---- 查询 ----
    float getPropellantMass()    const;
    float getMaxThrust()         const;
    float getExhaustVelocity()   const;

protected:
    Config m_config;
    float  m_propellantMass_kg;   // 当前剩余推进剂
};
