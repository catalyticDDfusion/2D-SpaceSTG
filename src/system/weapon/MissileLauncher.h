#pragma once
#include <SFML/System/Vector2.hpp>
#include "../armor/ModuleLink.h"   // ModuleLink (模块坐标+健康)
#include "../../contract/MissileAmmoType.h"   // Mission

// ============================================================
// MissileLauncher — 通用导弹发射管（无任务/无弹架绑定）
// ============================================================
class MissileLauncher {
public:
    MissileLauncher(float cooldown_s, int ownerType);

    int   ownerType()    const { return m_ownerType; }
    float getTimer()     const { return m_timer; }
    float getCooldown()  const { return m_cooldown; }
    bool  isAlive()      const { return m_alive && !m_module.destroyed(); }
    void  setAlive(bool a)     { m_alive = a; }

    void advance(float dt)      { m_timer += dt; }
    void spendCooldown()        { m_timer -= m_cooldown; }
    void clampTimerIdle()       { if (m_timer > m_cooldown) m_timer = m_cooldown; }

    void bindModule(ArmorSystem* a, int moduleId) { m_module.bind(a, moduleId); }
    bool isModuleBound()   const { return m_module.bound(); }
    sf::Vector2f moduleCenter() const { return m_module.center(); }

    // 发射管能力：当前所有水平管可打全部任务/弹种。
    bool accepts(Mission, const char*) const { return true; }

private:
    ModuleLink m_module;   // 发射管所属模块 (未绑定 = 从 hostPos 发射)
    float m_cooldown;
    float m_timer = 0.f;
    int   m_ownerType;
    bool  m_alive = true;
};
