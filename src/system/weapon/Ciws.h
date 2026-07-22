#pragma once
#include <SFML/Graphics.hpp>
#include <vector>
#include "Gun.h"
#include "AmmoType.h"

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

private:
    Gun   gun;
    int   ownerType;
    float minClosingTime;
};
