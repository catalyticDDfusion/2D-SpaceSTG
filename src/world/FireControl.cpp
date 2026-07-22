#include "FireControl.h"
#include "../entities/Missile.h"
#include <cmath>
#include <algorithm>

// ============================================================
// 构造
// ============================================================

FireControl::FireControl(int ownerType)
    : m_ownerType(ownerType)
{
}

// ============================================================
// 手动锁定
// ============================================================

void FireControl::lockShip(Body* ship) {
    if (m_lockedShip == ship) {
        unlockShip();   // 再次点击同一目标 → 取消锁定
    } else {
        m_lockedShip = ship;
    }
}

void FireControl::unlockShip() {
    m_lockedShip = nullptr;
}

// ============================================================
// 发射触发
// ============================================================

void FireControl::triggerASM() {
    if (!m_lockedShip || m_lockedShip->isDead()) return;

    // 如果已有正在执行的对舰导弹批次，忽略（等上一批打完）
    if (m_pendingASM.remaining > 0) return;

    m_pendingASM.target    = m_lockedShip;
    m_pendingASM.remaining = cfg.asmSalvoCount;
}

void FireControl::triggerNuke() {
    m_nukePending = true;
}

// ============================================================
// evaluate — 核心：每帧评估 → 返回 Orders
// ============================================================

FireControl::Orders FireControl::evaluate(
    float dt,
    const std::list<Missile>& allMissiles,
    sf::Vector2f hostPos, sf::Vector2f hostVel,
    int availableMissiles)
{
    (void)dt;
    Orders orders;

    // ── 1. 刷新航迹 ──
    m_trackStore.refresh(allMissiles, m_ownerType, hostPos, hostVel);

    auto threats = m_trackStore.threatsByTTI();

    // ── 2. CIWS 分配 ──
    orders.ciwsTarget = assignCIWS(threats, hostPos);

    // ── 3. 动能拦截器分配 ──
    orders.kineticTargets = assignKinetic(threats, hostPos, availableMissiles);

    // ── 4. 对舰导弹（消耗 pending 批次）──
    if (m_pendingASM.remaining > 0) {
        if (!m_pendingASM.target || m_pendingASM.target->isDead()) {
            // 目标已死亡，取消剩余
            m_pendingASM.remaining = 0;
            m_pendingASM.target = nullptr;
        } else {
            orders.launchASM  = true;
            orders.asmTarget  = m_pendingASM.target;
            // 本帧最多发射 = min(剩余, 可用弹药)
            orders.asmCount   = std::min(m_pendingASM.remaining, availableMissiles);
        }
    }

    // ── 5. 核拦截弹（边沿触发，单发）──
    if (m_nukePending) {
        orders.launchNuke    = true;
        orders.nukeAimPoint  = m_nukeAim;
        m_nukePending        = false;
    }

    return orders;
}

// ============================================================
// assignCIWS — 自动分配 CIWS 目标
// ============================================================

Missile* FireControl::assignCIWS(const std::vector<SensorTrack*>& threats,
                                  sf::Vector2f hostPos) {
    for (auto* t : threats) {
        if (!t->ptr || t->ptr->isDead()) continue;
        if (t->distance > cfg.ciwsMaxRange) continue;
        if (t->assignedCIWS > 0) continue;

        // 找到最近的有效威胁
        t->assignedCIWS = 1;
        return t->ptr;
    }
    return nullptr;
}

// ============================================================
// assignKinetic — 自动分配动能拦截器（支持多拦一）
// ============================================================

std::vector<Missile*> FireControl::assignKinetic(
    const std::vector<SensorTrack*>& threats,
    sf::Vector2f hostPos,
    int& availableMissiles)
{
    std::vector<Missile*> result;
    int launched = 0;

    for (auto* t : threats) {
        if (launched >= cfg.kineticMaxPerWave) break;
        if (!t->ptr || t->ptr->isDead()) continue;
        if (t->distance < cfg.kineticMinRange) continue;
        if (t->distance > cfg.kineticMaxRange) continue;
        if (availableMissiles <= 0) break;

        int needed = cfg.kineticPerTarget - t->assignedKinetic;
        if (needed <= 0) continue;

        int actual = 0;
        for (int i = 0; i < needed && launched < cfg.kineticMaxPerWave && availableMissiles > 0; ++i) {
            result.push_back(t->ptr);
            launched++;
            availableMissiles--;
            actual++;
        }
        t->assignedKinetic += actual;
    }

    return result;
}

// ============================================================
// 发射反馈 — ShipPlayer 执行后调用
// ============================================================

void FireControl::reportASMLaunched(int count) {
    m_pendingASM.remaining -= count;
    if (m_pendingASM.remaining <= 0) {
        m_pendingASM.remaining = 0;
        m_pendingASM.target    = nullptr;
    }
}

void FireControl::reportKineticLaunched(int count) {
    // 已通过 assignKinetic 消耗 availableMissiles
    (void)count;
}
