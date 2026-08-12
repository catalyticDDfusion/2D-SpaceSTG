#pragma once
#include <SFML/Graphics.hpp>
#include <vector>
#include "Gun.h"
#include "AmmoType.h"
#include "../armor/ModuleLink.h"   // ModuleLink (模块坐标+健康)

class Missile;
class Bullet;

// ============================================================
// Ciws — 近防炮模块（船上物理炮台）
// ============================================================
// 自主扫描来袭导弹 → 预判瞄准 → 调用内部 Gun 开火拦截。
// 内部 Gun 自带 CIWS 弹药。
// ============================================================
class Ciws {
public:
    // ammo: CIWS 弹种, capacity: 携弹量, cooldown: 开火冷却(s)
    // owner: 0=player 1=enemy, closingTime: 最小拦截时间阈值(s)
    // muzzleDist: 炮口偏移(m)
    Ciws(const AmmoType& ammo, int capacity, float cooldown,
         int owner, float closingTime, float muzzleDist);

    // 新接口：接收 FireControl 指定的目标（可以为 nullptr = 不射击）
    void update(float deltaTime, sf::Vector2f hostPos, sf::Vector2f hostVel,
                Missile* target, std::vector<Bullet>& bullets,
                int& bulletId);

    // 查询
    Gun&       getGun()       { return gun; }
    const Gun& getGun() const { return gun; }

    // ── 模块存活 (绑定模块后 = 内部炮存活 && 模块未摧毁) ──
    bool isAlive() const { return gun.isAlive() && !m_module.destroyed(); }

    // ── 模块绑定 (炮台挂架: 坐标 + 健康) ──
    void bindModule(ArmorSystem* a, int moduleId) { m_module.bind(a, moduleId); }
    bool isModuleBound() const { return m_module.bound(); }

private:
    Gun        gun;
    ModuleLink m_module;   // 炮台所属模块 (未绑定 = 从 hostPos 射击)
    int   ownerType;
    float minClosingTime;
};
