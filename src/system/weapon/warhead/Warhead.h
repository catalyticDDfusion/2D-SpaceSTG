#pragma once
#include <SFML/System/Vector2.hpp>
#include <vector>
#include <list>
#include "../../armor/ArmorMaterial.h"  // DamagePacket

class Missile;
class ArmorSystem;
class warHeadExplosion;

// ============================================================
// DetonationContext — 战斗部引爆时所需的外部信息
// ============================================================
struct DetonationContext {
    sf::Vector2f position;                       // 爆心世界坐标
    sf::Vector2f velocity;                       // 爆炸初速 (用于视觉漂移)
    const std::vector<ArmorSystem*>& armorTargets; // 范围内所有装甲
    std::list<Missile>& missiles;              // 链式反应目标
    int ownerType = 0;                           // 0=player, 1=enemy
};

// ============================================================
// Warhead — 战斗部基类
// ============================================================
class Warhead {
public:
    virtual ~Warhead() = default;

    // 弹头物理质量 (kg)。核弹头同时也是等离子体质量。
    float mass_kg = 0.f;

    // 引爆（近炸 / 碰炸 / 空爆）
    // 返回爆炸视觉特效
    virtual warHeadExplosion detonate(const DetonationContext& ctx) const = 0;

    // 动能碰撞（导弹本体撞击，传入残余质量和速度）
    // 核/破片头返回空包；动能头据此构造 DamagePacket
    virtual DamagePacket onKineticImpact(float residualMass_kg,
                                          float impactVelocity_mps) const;

    virtual const char* getName() const = 0;
};

// 默认实现：空包
inline DamagePacket Warhead::onKineticImpact(float, float) const {
    return DamagePacket{};
}
