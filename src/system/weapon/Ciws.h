#pragma once
#include <SFML/Graphics.hpp>
#include <vector>
#include "Gun.h"
#include "../../contract/AmmoType.h"
#include "../armor/ModuleLink.h"   // ModuleLink (模块坐标+健康)

class Missile;
class Bullet;

// ============================================================
// Ciws — 近防炮模块（船上物理炮台）
// ============================================================
// 目标由 FireControl 指定 → 预判矄准 → 调用内部 Gun 开火拦截。
// 内部 Gun 自带 CIWS 弹药。
// ============================================================
class Ciws {
public:
    // ammo: CIWS 弹种, capacity: 携弹量, cooldown: 开火冷却(s)
    // owner: 0=player 1=enemy, closingTime: 最小拦截时间阈值(s)
    Ciws(const AmmoType& ammo, int capacity, float cooldown,
         int owner, float closingTime);

    void update(float deltaTime, sf::Vector2f hostPos, sf::Vector2f hostVel,
                float shipWorldAngleRad, Missile* target,
                std::vector<Bullet>& bullets, int& bulletId);

    void configureBarrel(const Gun::BarrelDef& b) { gun.configureBarrel(b); }

    Gun&       getGun()       { return gun; }
    const Gun& getGun() const { return gun; }

    bool isAlive() const { return gun.isAlive() && !m_module.destroyed(); }

    void bindModule(ArmorSystem* a, int moduleId) { m_module.bind(a, moduleId); }
    bool isModuleBound() const { return m_module.bound(); }
    int  boundModuleId() const { return m_module.moduleId; }   // 炮管取模块配色
    sf::Vector2f mountCenter(sf::Vector2f fallback) const {
        return m_module.bound() ? m_module.center() : fallback;
    }

private:
    Gun        gun;
    ModuleLink m_module;   // 炮台所属模块 (未绑定 = 从 hostPos 射击)
    int   ownerType;
    float minClosingTime;
};
