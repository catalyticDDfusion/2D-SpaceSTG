#pragma once
#include <SFML/System/Vector2.hpp>
#include <vector>
#include <list>
#include <deque>
#include "MissileAmmoType.h"
#include "../armor/ModuleLink.h"   // ModuleLink (模块坐标+健康)

class Missile;
class MissileMagazine;
class Body;

// ============================================================
// MissileLauncher — 导弹发射器模块 (FIFO 队列)
// ============================================================
// 直接引用 MissileMagazine 存储模块获取弹药。
// 不依赖 AmmoDistributor。
//
// 拦截弹走 FIFO 队列：FireControl → enqueue(target)
//                    每帧 update() → 冷却到 → pop → 发射
// 对舰导弹走 tryLaunch()（手动触发，不走队列）
// ============================================================
class MissileLauncher {
public:
    MissileLauncher(float cooldown_s, int ownerType);

    void setMagazine(MissileMagazine* mag) { m_magazine = mag; }

    // ── 批次提交（拦截弹自动发射用）──
    void setBaseCmd(const LaunchCommand& cmd) { m_baseCmd = cmd; }

    /// FireControl 提交一个批次：展开为 totalCount 个 LaunchCommand 入 FIFO
    void submitBatch(int batchId, Missile* target, int totalCount);

    /// 每帧调用：冷却到了就消费队列（检查目标存活，跳过死目标）
    void update(float dt,
                sf::Vector2f hostPos, sf::Vector2f hostVel,
                std::list<Missile>& missiles);

    // ── 直接发射（对舰导弹等手动触发，不走队列）──
    bool tryLaunch(float dt,
                   sf::Vector2f hostPos, sf::Vector2f hostVel,
                   Body* target,
                   const LaunchCommand& cmdOverrides,
                   std::list<Missile>& missiles);

    float getTimer()    const { return m_timer; }
    float getCooldown() const { return m_cooldown; }
    bool  isAlive()     const { return m_alive && !m_module.destroyed(); }
    void  setAlive(bool a)    { m_alive = a; }

    // ── 模块绑定 (发射器挂架: 坐标 + 健康) ──
    void bindModule(ArmorSystem* a, int moduleId) { m_module.bind(a, moduleId); }
    bool isModuleBound() const { return m_module.bound(); }

private:
    MissileMagazine* m_magazine = nullptr;
    ModuleLink m_module;   // 发射器所属模块 (未绑定 = 从 hostPos 发射)
    float m_cooldown;
    float m_timer = 0.f;
    int   m_ownerType;
    bool  m_alive = true;

    // FIFO 队列（每个元素是一个完整的 LaunchCommand）
    std::deque<LaunchCommand> m_queue;
    LaunchCommand             m_baseCmd;
};
