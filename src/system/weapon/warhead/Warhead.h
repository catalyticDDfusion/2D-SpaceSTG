#pragma once
#include <SFML/System/Vector2.hpp>
#include <vector>
#include <list>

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

    virtual const char* getName() const = 0;

    // 动能战斗部：命中后蜕皮成投射物走 crater 管线
    virtual bool isKinetic() const { return false; }
};
