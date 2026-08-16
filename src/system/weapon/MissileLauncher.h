#pragma once
#include <SFML/System/Vector2.hpp>
#include "../armor/ModuleLink.h"   // ModuleLink (模块坐标+健康)

// ============================================================
// MissileLauncher — 通用导弹发射管（无任务/无弹架绑定）
// ============================================================
// 现在是一根"管"：只有冷却 + 模块健康。任务与弹药架归属在
// Magazine 模块；发射请求进共享双优先级队列（ShipHardware 持有），
// 任意存活管每帧自取队首请求发射 → 多管互为备份。
// 队列消费逻辑在 ShipHardware::updateLaunchers，本类不持队列。
// ============================================================
class MissileLauncher {
public:
    MissileLauncher(float cooldown_s, int ownerType);

    int   ownerType()    const { return m_ownerType; }
    float getTimer()     const { return m_timer; }
    float getCooldown()  const { return m_cooldown; }
    bool  isAlive()      const { return m_alive && !m_module.destroyed(); }
    void  setAlive(bool a)     { m_alive = a; }

    // 每帧推进计时器（空闲封顶由 updateLaunchers 按队列空态处理）
    void advance(float dt)      { m_timer += dt; }
    void spendCooldown()        { m_timer -= m_cooldown; }   // 发射后扣除
    void clampTimerIdle()       { if (m_timer > m_cooldown) m_timer = m_cooldown; }

    // ── 模块绑定 (发射管挂架: 坐标 + 健康) ──
    void bindModule(ArmorSystem* a, int moduleId) { m_module.bind(a, moduleId); }
    bool isModuleBound()   const { return m_module.bound(); }
    sf::Vector2f moduleCenter() const { return m_module.center(); }

private:
    ModuleLink m_module;   // 发射管所属模块 (未绑定 = 从 hostPos 发射)
    float m_cooldown;
    float m_timer = 0.f;
    int   m_ownerType;
    bool  m_alive = true;
};
