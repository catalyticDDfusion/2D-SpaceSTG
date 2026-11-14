#pragma once
#include <SFML/System/Vector2.hpp>
#include <vector>

class ArmorSystem;
class ParticleSystem;

// ============================================================
// exhaust — 尾焰(伤害/声音) 世界层统一出口
// ============================================================
// ============================================================
namespace exhaust {

// 尾焰装甲伤害（阵营无关）。以 origin 为喷口、沿 axisDir 的锥对 targets 装甲做射线烧蚀。
// @param origin            喷口世界坐标（引擎）
// @param axisDir           锥轴(单位向量, 背离船体) = 尾焰轴
// @param tanH              氢层锥半角正切(小角度≈rad) —— 伤害唯一的锥角口径
// @param jetPower          喷射功率(W), 总能量 = jetPower × dt
// @param targets           目标 ArmorSystem（与 targetVelocities 同序）
// @param targetVelocities  目标速度(同序, 供粒子继承)
// @param particles         粒子系统(非 null 时发射烧蚀粒子)
void applyArmorDamage(const std::vector<ArmorSystem*>& targets,
                      const std::vector<sf::Vector2f>& targetVelocities,
                      sf::Vector2f origin, sf::Vector2f axisDir,
                      float tanH, float jetPower,
                      ParticleSystem* particles, float dt);

bool thrustSoundActive(float waterFlow);

} // namespace exhaust
