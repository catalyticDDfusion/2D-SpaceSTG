#pragma once
#include <SFML/System/Vector2.hpp>
#include <vector>

class ArmorSystem;
class ParticleSystem;

// ============================================================
// AreaDamage — 尾焰喷射 (表现侧入口)
// ============================================================
// ============================================================
namespace AreaDamage {

/// 尾焰喷射 — V2 规格
/// @param origin           喷口世界坐标
/// @param thrustDir        尾焰轴 (单位向量, 背离船体)
/// @param halfRadH          氢层锥半角 theta_H (rad) —— 唯一的锥角口径
/// @param power_W              喷射功率 (W)
/// @param dt               帧时间 (s), 总能量 = power_W × dt
/// @param targets          目标 ArmorSystem 指针
/// @param targetVelocities 目标速度 (与 targets 同序, 粒子继承)
/// @param particles        粒子系统 (非 null 时发射烧蚀粒子)
void ProcessExhaust(sf::Vector2f origin, sf::Vector2f thrustDir,
                    float halfRadH,
                    float power_W, float dt,
                    const std::vector<ArmorSystem*>& targets,
                    const std::vector<sf::Vector2f>& targetVelocities = {},
                    ParticleSystem* particles = nullptr);

} // namespace AreaDamage
