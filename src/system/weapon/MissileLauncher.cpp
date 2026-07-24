#include "MissileLauncher.h"
#include "MissileMagazine.h"
#include "../../entities/Missile.h"
#include "../../world/music.h"
#include <cmath>

MissileLauncher::MissileLauncher(float cooldown_s, int ownerType)
    : m_cooldown(cooldown_s), m_ownerType(ownerType)
{
}

// ============================================================
// 批次提交 — FireControl 调用，展开为 N 个 LaunchCommand 入队
// ============================================================

void MissileLauncher::submitBatch(int batchId, Body* target, int totalCount) {
    if (!target || target->isDead()) return;

    for (int i = 0; i < totalCount; ++i) {
        LaunchCommand cmd = m_baseCmd;
        cmd.target  = target;
        cmd.batchId = batchId;
        m_queue.push_back(cmd);
    }
}

// ============================================================
// FIFO 消费 — 每帧冷却到就发射
// ============================================================

void MissileLauncher::update(float dt,
                              sf::Vector2f hostPos, sf::Vector2f hostVel,
                              std::list<Missile>& missiles) {
    m_timer += dt;
    if (!m_alive || !m_magazine) return;

    while (m_timer >= m_cooldown && !m_queue.empty()) {
        LaunchCommand cmd = m_queue.front();
        m_queue.pop_front();

        if (!cmd.target || cmd.target->isDead())
            continue;  // 死目标跳过，不消耗冷却

        if (!m_magazine->canSpend(1))
            return;    // 弹药耗尽，保留队列等补弹

        const MissileAmmoType& ammo = m_magazine->getAmmoType();

        missiles.emplace_back(hostPos, hostVel, m_ownerType,
                               cmd.target, ammo, cmd);

        m_magazine->spend(ammo.ammoPerShot);
        m_timer -= m_cooldown;

        if (m_ownerType == 0) {
            SoundEffectPlayer::getInstance().play("launch", 120.f, 1.f);
        }
    }
}

// ============================================================
// 直接发射（对舰导弹等手动触发，不走队列）
// ============================================================

bool MissileLauncher::tryLaunch(float dt,
                                 sf::Vector2f hostPos, sf::Vector2f hostVel,
                                 Body* target,
                                 const LaunchCommand& cmdOverrides,
                                 std::list<Missile>& missiles) {
    m_timer += dt;
    if (m_timer < m_cooldown) return false;
    if (!m_alive) return false;
    if (!m_magazine) return false;
    if (!target) return false;

    if (!m_magazine->canSpend(1)) return false;

    const MissileAmmoType& ammo = m_magazine->getAmmoType();

    // 合并发射指令：cmdOverrides 优先，fallback 到弹种默认
    LaunchCommand finalCmd;
    finalCmd.target          = target;
    finalCmd.guidance        = cmdOverrides.target
        ? cmdOverrides.guidance   : ammo.defaultGuidance;
    finalCmd.navGain         = cmdOverrides.target
        ? cmdOverrides.navGain    : ammo.defaultNavGain;
    finalCmd.fuze            = cmdOverrides.target
        ? cmdOverrides.fuze       : ammo.defaultFuze;
    finalCmd.proxDist        = cmdOverrides.target
        ? cmdOverrides.proxDist   : ammo.defaultProxDist;
    finalCmd.contactStandoff = cmdOverrides.target
        ? cmdOverrides.contactStandoff : ammo.defaultStandoff;
    finalCmd.isInterceptor   = cmdOverrides.isInterceptor;
    // batchId 保持 -1（手动发射不属于批次）

    finalCmd.target = target;

    missiles.emplace_back(hostPos, hostVel, m_ownerType,
                           target, ammo, finalCmd);

    m_magazine->spend(ammo.ammoPerShot);
    m_timer = 0.f;

    if (m_ownerType == 0) {
        SoundEffectPlayer::getInstance().play("launch", 120.f, 1.f);
    }

    return true;
}
