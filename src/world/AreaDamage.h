#pragma once
#include <SFML/System/Vector2.hpp>
#include <vector>

class ArmorSystem;
class ParticleSystem;

// ============================================================
// AreaDamage — 核弹 & 尾焰面积杀伤
// ============================================================
namespace AreaDamage {

/// 单条射线
struct Ray {
    sf::Vector2f origin;
    sf::Vector2f dir;         // 单位向量
    float maxDist   = 0.f;
    float energy0   = 0.f;    // 原点处能量 (J)
    float impulse0  = 0.f;    // 原点处冲量 (N·s)
};

/// 核弹爆炸 (各向同性, 真空核爆)
/// @param origin          爆心世界坐标
/// @param yield_J         核弹头总当量 (J), 10 kt TNT ≈ 4.184e13 J
/// @param warheadMass_kg  弹头质量 (kg), 影响等离子冲量
/// @param eta_kinetic     动能占比 (0~1), 默认 0.05, 不同弹头手动插值
/// @param targets         范围内所有船的 Armor 指针
void ProcessNuke(sf::Vector2f origin, float yield_J,
                 float warheadMass_kg, float eta_kinetic,
                 const std::vector<ArmorSystem*>& targets);

/// 尾焰喷射
/// @param origin           喷口世界坐标
/// @param thrustDir        推力方向 (单位向量, 尾焰朝反方向)
/// @param halfRadO, halfRadH  氧/氢层锥半角 (rad, 小角度 ≈tan)
/// @param power_W              喷射功率 (W)
/// @param dt               帧时间 (s), 总能量 = power_W × dt
/// @param targets          目标 ArmorSystem 指针
/// @param targetVelocities 目标速度 (与 targets 同序, 粒子继承)
/// @param particles        粒子系统 (非 null 时发射烧蚀粒子)
void ProcessExhaust(sf::Vector2f origin, sf::Vector2f thrustDir,
                    float halfRadO, float halfRadH,
                    float power_W, float dt,
                    const std::vector<ArmorSystem*>& targets,
                    const std::vector<sf::Vector2f>& targetVelocities = {},
                    ParticleSystem* particles = nullptr);

} // namespace AreaDamage
