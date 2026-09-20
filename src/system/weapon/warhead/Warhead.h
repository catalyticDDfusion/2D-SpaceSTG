#pragma once
#include <SFML/System/Vector2.hpp>
#include <vector>
#include <list>

class Missile;
class ArmorSystem;
struct Material;

// ============================================================
// DetonationContext — 战斗部引爆时所需的外部信息
// ============================================================
struct DetonationContext {
    sf::Vector2f position;                       // 爆心世界坐标
    sf::Vector2f velocity;                       // 爆炸初速 (用于视觉漂移)
    const std::vector<ArmorSystem*>& armorTargets; // 范围内所有装甲（★ 已含存活导弹）
    std::list<Missile>& missiles;              // 同场其它导弹（当前无消费者，留白）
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
    // 只做伤害。视听效果由战斗部自己内置（核弹闪光+音效等）。
    virtual void detonate(const DetonationContext& ctx) const = 0;

    virtual const char* getName() const = 0;

    // 动能战斗部：命中后蜕皮成投射物走 crater 管线
    virtual bool isKinetic() const { return false; }

    // 蜕皮投射物的材料（碰撞系统取密度算弹芯长度）。
    // ★ 与 isKinetic() 配对：仅动能战斗部返回非空，其余一律 nullptr。
    //   调用方据此拿材料，不必向下转型到具体子类。
    virtual const Material* projectileMaterial() const { return nullptr; }
};
