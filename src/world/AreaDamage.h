#pragma once
#include <SFML/System/Vector2.hpp>
#include <vector>

class ArmorSystem;
class ParticleSystem;

// ============================================================
// AreaDamage — 尾焰喷射 (表现侧入口)
// ============================================================
// ★ 本文件现在只剩 ProcessExhaust。
//   核爆 / 射线那部分（Ray、ApplyRay、ProcessNuke）已拆到
//   system/armor/NukeDamage.* —— 那半边是纯 sim，不认识粒子。
//   分工：射线打在哪片甲、吸收多少能量由 NukeDamage::ApplyRay 算（sim），
//         打中之后发不发烧蚀粒子、发多少由这里决定（表现）。
// ============================================================
namespace AreaDamage {

/// 尾焰喷射 — V2 规格（常量与推导见 AreaDamage.cpp 顶部）
///   单射线 = E_total × w(theta) × dtheta/(2*theta_H) × D/(r*theta_H + D)
///     w(theta) = (pi/2)cos(pi*theta/(2*theta_H))，theta 相对【尾焰轴】，锥内均值 1
///     D = 1 m（甲片"每米宽度"虚拟深度）；命中条数∝1/r × 沿程∝1/r ⇒ 二次反比
///   采样：窗口 = [船心 ± 1.5×船半张角] ∩ [轴 ± theta_H]，粗筛 2.5×船半张角
/// @param origin           喷口世界坐标
/// @param thrustDir        尾焰轴 (单位向量, 背离船体)
/// @param halfRadO          氧层锥半角 (rad) —— V2 已不参与伤害衰减，保留形参
/// @param halfRadH          氢层锥半角 theta_H (rad) —— 唯一的锥角口径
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
