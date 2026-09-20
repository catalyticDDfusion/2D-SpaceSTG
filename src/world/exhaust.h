#pragma once
#include <SFML/System/Vector2.hpp>
#include <vector>

class ArmorSystem;
class ParticleSystem;

// ============================================================
// exhaust — 尾焰(伤害/声音) 世界层统一出口
// ============================================================
// 分工：
//   · 引擎(反应堆/FusionEngine)  算出尾焰物理参数(维度/流率/注水/锥角)
//   · 船体(ShipEntity)           提供喷口几何(世界坐标/轴向)，含 Nozzle 锚点
//   · 本模块                    接收两者汇合的输入，只做【伤害】与【声音】判定；
//                               不挂具体舰船类，阵营无关。
// 渲染不在本模块：JetExhaust(引擎内) / ExhaustImpingement(烧蚀) / SimpleExhaustRenderer(敌舰)。
// ============================================================
namespace exhaust {

// 尾焰装甲伤害（阵营无关）。以 origin 为喷口、沿 axisDir 的锥对 targets 装甲做射线烧蚀。
// @param origin            喷口世界坐标（引擎）
// @param axisDir           锥轴(单位向量, 背离船体) = 尾焰轴
// @param tanH              氢层锥半角正切(小角度≈rad) —— 伤害唯一的锥角口径
//                          （氧层 tanO 不参与伤害，故不再经本函数传递）
// @param jetPower          喷射功率(W), 总能量 = jetPower × dt
// @param targets           目标 ArmorSystem（与 targetVelocities 同序）
// @param targetVelocities  目标速度(同序, 供粒子继承)
// @param particles         粒子系统(非 null 时发射烧蚀粒子)
void applyArmorDamage(const std::vector<ArmorSystem*>& targets,
                      const std::vector<sf::Vector2f>& targetVelocities,
                      sf::Vector2f origin, sf::Vector2f axisDir,
                      float tanH, float jetPower,
                      ParticleSystem* particles, float dt);

// 推进音门控：加力注水工质在流动(waterFlow>0)才有尾焰/推进音；
// 纯巡航(按 W、无注水)不响。
bool thrustSoundActive(float waterFlow);

} // namespace exhaust
