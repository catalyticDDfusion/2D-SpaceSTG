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

void MissileLauncher::submitBatch(int batchId, Missile* target, int totalCount) {
    if (!target || target->isDead()) return;
    unsigned long long targetId = target->getId();

    for (int i = 0; i < totalCount; ++i) {
        LaunchCommand cmd = m_baseCmd;
        cmd.target   = target;
        cmd.targetId = targetId;   // ★ 记录稳定 ID，消费时校验存活
        cmd.batchId  = batchId;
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
    if (m_queue.empty() && m_timer > m_cooldown) m_timer = m_cooldown;  // 空闲封顶，防静默后连发
    if (!isAlive() || !m_magazine) return;   // 绑定模块后含模块摧毁检查

    // 绑定模块后从发射器挂架位置发射
    if (m_module.bound()) hostPos = m_module.center();

    const MissileAmmoType& ammo = m_magazine->getAmmoType();  // 弹种提前取出，canSpend/spend 一致

    while (m_timer >= m_cooldown && !m_queue.empty()) {
        // ★ 先检查弹药再出队：耗尽时保留队列等补弹（原实现先 pop 再丢命令）
        if (!m_magazine->canSpend(ammo.ammoPerShot))
            return;

        LaunchCommand cmd = m_queue.front();
        m_queue.pop_front();

        // ★ 目标以稳定 ID 校验存活（防止解引用已销毁的导弹节点）
        Body* liveTarget = nullptr;
        if (cmd.targetId != 0) {
            for (auto& m : missiles) {
                if (m.getId() == cmd.targetId && !m.isDead()) { liveTarget = &m; break; }
            }
            if (!liveTarget) continue;  // 目标已销毁/死亡 → 丢弃该命令
        } else {
            if (!cmd.target || cmd.target->isDead())
                continue;
            liveTarget = cmd.target;
        }

        missiles.emplace_back(hostPos, hostVel, m_ownerType,
                               liveTarget, ammo, cmd);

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
    if (!isAlive()) return false;   // 绑定模块后含模块摧毁检查
    if (!m_magazine) return false;
    if (!target) return false;

    const MissileAmmoType& ammo = m_magazine->getAmmoType();

    if (!m_magazine->canSpend(ammo.ammoPerShot)) return false;

    // 绑定模块后从发射器挂架位置发射
    if (m_module.bound()) hostPos = m_module.center();

    // 合并发射指令：cmdOverrides 优先，fallback 到弹种默认
    LaunchCommand finalCmd;
    finalCmd.target          = target;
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
