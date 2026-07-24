#include "FireControl.h"
#include "../entities/Missile.h"
#include "../system/weapon/MissileLauncher.h"
#include <cmath>
#include <algorithm>

// ============================================================
// 全局批次计数器（分阵营）
// ============================================================
static std::unordered_map<const Body*, int> s_globalBatches[2];  // [ownerType]

static int globalBatchCount(const Body* target, int ownerType) {
    auto it = s_globalBatches[ownerType].find(target);
    return (it != s_globalBatches[ownerType].end()) ? it->second : 0;
}

static void incGlobalBatches(const Body* target, int ownerType) {
    s_globalBatches[ownerType][target]++;
}

static void decGlobalBatches(const Body* target, int ownerType) {
    auto it = s_globalBatches[ownerType].find(target);
    if (it != s_globalBatches[ownerType].end()) {
        if (--it->second <= 0)
            s_globalBatches[ownerType].erase(it);
    }
}

// ============================================================
// 静态 ID 计数器
// ============================================================
int FireControl::s_nextBatchId = 1;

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
        unlockShip();
    } else {
        m_lockedShip = ship;
    }
}

void FireControl::unlockShip() {
    m_lockedShip = nullptr;
    m_pendingASM.target    = nullptr;
    m_pendingASM.remaining = 0;
}

// ============================================================
// 发射触发
// ============================================================

void FireControl::triggerASM() {
    if (!m_lockedShip || m_lockedShip->isDead()) return;
    if (m_pendingASM.remaining > 0) return;

    m_pendingASM.target    = m_lockedShip;
    m_pendingASM.remaining = cfg.asmSalvoCount;
}

void FireControl::triggerNuke() {
    m_nukePending = true;
}

// ============================================================
// updateBatches — 更新所有批次状态，清理死批次
// ============================================================

void FireControl::updateBatches(const std::list<Missile>& allMissiles) {
    for (auto it = m_batches.begin(); it != m_batches.end(); ) {
        it->second.update(allMissiles);
        if (it->second.isDead()) {
            decGlobalBatches(it->second.target, m_ownerType);
            it = m_batches.erase(it);
        } else {
            ++it;
        }
    }
}

// ============================================================
// evaluate — 核心：每帧评估 → 返回 Orders
// ============================================================

FireControl::Orders FireControl::evaluate(
    float dt,
    const std::list<Missile>& allMissiles,
    sf::Vector2f hostPos, sf::Vector2f hostVel,
    MissileLauncher* kineticLauncher)
{
    (void)dt;
    Orders orders;

    // ── 1. 刷新航迹 ──
    m_trackStore.refresh(allMissiles, m_ownerType, hostPos, hostVel, cfg.phi);
    m_trackStore.removeDead();
    auto threats = m_trackStore.threatsByTTI();

    // ── 2. 更新已有批次，清理死批次 ──
    updateBatches(allMissiles);

    // ── 3. CIWS 分配 ──
    orders.ciwsTarget = assignCIWS(threats, hostPos);

    // ── 4. 批次拦截器分配 ──
    if (kineticLauncher)
        assignBatches(threats, allMissiles, *kineticLauncher);

    // ── 5. 对舰导弹 ──
    if (m_pendingASM.remaining > 0) {
        if (!m_pendingASM.target || m_pendingASM.target->isDead()) {
            m_pendingASM.remaining = 0;
            m_pendingASM.target = nullptr;
        } else {
            orders.launchASM  = true;
            orders.asmTarget  = m_pendingASM.target;
            orders.asmCount   = m_pendingASM.remaining;
        }
    }

    // ── 6. 核拦截弹 ──
    if (m_nukePending) {
        orders.launchNuke    = true;
        orders.nukeAimPoint  = m_nukeAim;
        m_nukePending        = false;
    }

    return orders;
}

// ============================================================
// assignCIWS — 只攻击最紧迫的（满足严格条件）
// ============================================================

Missile* FireControl::assignCIWS(const std::vector<SensorTrack*>& threats,
                                  sf::Vector2f hostPos) {
    for (auto* t : threats) {
        if (!t->ptr || t->ptr->isDead()) continue;
        if (t->sinTheta > cfg.phi * 0.5f) continue;
        if (t->timeToClosest > cfg.ciwsMaxTime) continue;

        return t->ptr;
    }
    return nullptr;
}

// ============================================================
// assignBatches — 批次分配（按批次计数，非单发计数）
// ============================================================

void FireControl::assignBatches(
    const std::vector<SensorTrack*>& threats,
    const std::list<Missile>& allMissiles,
    MissileLauncher& launcher)
{
    for (auto* t : threats) {
        if (!t->ptr || t->ptr->isDead()) continue;

        // 本舰是否已有对此目标的活跃批次？
        auto it = m_batches.find(t->ptr);
        if (it != m_batches.end() && it->second.isAlive())
            continue;

        // 全局批次数是否已达上限？
        if (globalBatchCount(t->ptr, m_ownerType) >= cfg.maxBatchesGlobal)
            continue;

        // 创建新批次
        int id = s_nextBatchId++;
        m_batches.emplace(t->ptr, FireBatch(id, t->ptr, cfg.batchSize));
        incGlobalBatches(t->ptr, m_ownerType);

        launcher.submitBatch(id, t->ptr, cfg.batchSize);
    }
}

// ============================================================
// 发射反馈
// ============================================================

void FireControl::reportASMLaunched(int count) {
    m_pendingASM.remaining -= count;
    if (m_pendingASM.remaining <= 0) {
        m_pendingASM.remaining = 0;
        m_pendingASM.target    = nullptr;
    }
}
