#pragma once
#include <SFML/System/Vector2.hpp>
#include <vector>
#include <list>
#include "MissileAmmoType.h"

class Missile;
class MissileMagazine;
class Body;

// ============================================================
// MissileLauncher — 导弹发射器模块
// ============================================================
// 直接引用 MissileMagazine 存储模块获取弹药。
// 不依赖 AmmoDistributor。
// ============================================================
class MissileLauncher {
public:
    MissileLauncher(float cooldown_s, int ownerType);

    void setMagazine(MissileMagazine* mag) { m_magazine = mag; }

    // 尝试发射。target: 锁定目标 (nullptr = 无制导)
    // cmdOverrides: 覆盖弹种默认的发射指令
    // 返回 true = 本帧成功发射
    bool tryLaunch(float dt,
                   sf::Vector2f hostPos, sf::Vector2f hostVel,
                   Body* target,
                   const LaunchCommand& cmdOverrides,
                   std::list<Missile>& missiles);

    float getTimer()    const { return m_timer; }
    float getCooldown() const { return m_cooldown; }
    bool  isAlive()     const { return m_alive; }
    void  setAlive(bool a)    { m_alive = a; }

private:
    MissileMagazine* m_magazine = nullptr;
    float m_cooldown;
    float m_timer = 0.f;
    int   m_ownerType;
    bool  m_alive = true;
};
