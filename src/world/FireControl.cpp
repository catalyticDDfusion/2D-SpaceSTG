#include "FireControl.h"
#include "../entities/Missile.h"
#include "../shipyard/ShipHardware.h"
#include "../system/weapon/MissileMagazine.h"
#include <cmath>
#include <algorithm>

// ============================================================
// 全局批次计数器（分阵营）
// 键 = 目标导弹稳定 ID（Missile::getId），防裸指针悬空/ABA
// ============================================================
static std::unordered_map<unsigned long long, int> s_globalBatches[2];  // [ownerType]

static int globalBatchCount(unsigned long long targetId, int ownerType) {
    auto it = s_globalBatches[ownerType].find(targetId);
    return (it != s_globalBatches[ownerType].end()) ? it->second : 0;
}

static void incGlobalBatches(unsigned long long targetId, int ownerType) {
    s_globalBatches[ownerType][targetId]++;
}

static void decGlobalBatches(unsigned long long targetId, int ownerType) {
    auto it = s_globalBatches[ownerType].find(targetId);
    if (it != s_globalBatches[ownerType].end()) {
        if (--it->second <= 0)
            s_globalBatches[ownerType].erase(it);
    }
}

int FireControl::s_nextBatchId = 1;


FireControl::FireControl(int ownerType, const CombatDef& combat)
    : m_ownerType(ownerType)
    , combat(combat)
{
}

FireControl::~FireControl() {
    // ★ 析构时清理本舰所有批次占用的全局计数
    //   （敌舰被击毁时 FireControl 随 ShipEnemy 析构，否则计数永久泄漏压制拦截）
    for (auto& kv : m_batches) {
        decGlobalBatches(kv.second.targetId, m_ownerType);
    }
}

void FireControl::resetGlobalBatches() {
    s_globalBatches[0].clear();
    s_globalBatches[1].clear();
}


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


void FireControl::triggerASM(int count) {
    if (!m_lockedShip || m_lockedShip->isDead()) return;
    if (m_pendingASM.remaining > 0) return;

    m_pendingASM.target    = m_lockedShip;
    m_pendingASM.remaining = (count > 0) ? count : combat.asmSalvoCount;
}

void FireControl::triggerNuke() {
    m_nukePending = true;
}


void FireControl::updateBatches(const std::list<Missile>& allMissiles) {
    for (auto it = m_batches.begin(); it != m_batches.end(); ) {
        it->second.update(allMissiles);
        if (it->second.isDead()) {
            decGlobalBatches(it->second.targetId, m_ownerType);
            it = m_batches.erase(it);
        } else {
            ++it;
        }
    }
}


FireControl::Orders FireControl::evaluate(
    float dt,
    const std::list<Missile>& allMissiles,
    sf::Vector2f hostPos, sf::Vector2f hostVel,
    ShipHardware& hw)
{
    (void)dt;
    Orders orders;

    m_trackStore.refresh(allMissiles, m_ownerType, hostPos, hostVel, combat.phi);
    m_trackStore.removeDead();
    const auto& threats = m_trackStore.threatsByTTI();

    updateBatches(allMissiles);

    orders.ciwsTarget = assignCIWS(threats, hostPos);

    assignBatches(threats, allMissiles, hw);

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

    if (m_nukePending) {
        orders.launchNuke    = true;
        orders.nukeAimPoint  = m_nukeAim;
        m_nukePending        = false;
    }

    return orders;
}


Missile* FireControl::assignCIWS(const std::vector<SensorTrack*>& threats,
                                  sf::Vector2f hostPos) {
    // ★ 这里同时是「近防炮处置结论」的唯一写点（渲染侧只读）：
    //   遍历时先清零、再按门限打候选标记，故别处不需要维护它。
    // ★ 返回值 = 第一个通过门限的威胁；遍历完整列表是为了把「近防炮威胁名单」全部标出。
    Missile* target = nullptr;
    for (auto* t : threats) {
        t->ciwsCandidate = false;   // 本帧重算（threats 覆盖全部航迹）
        t->ciwsTarget    = false;

        if (!t->ptr || t->ptr->isDead()) continue;
        if (t->sinTheta > combat.phi * 0.5f) continue;
        if (t->timeToClosest > combat.ciwsMaxTime) continue;

        t->ciwsCandidate = true;
        if (!target) {              // 头名 = 当前分配目标
            target = t->ptr;
            t->ciwsTarget = true;
        }
    }
    return target;
}


void FireControl::assignBatches(
    const std::vector<SensorTrack*>& threats,
    const std::list<Missile>& allMissiles,
    ShipHardware& hw)
{
    // 无"声明了拦截任务"的备弹 → 不创建批次（拦截能力不存在）
    MissileMagazine* mag = nullptr;
    const int slotIdx = hw.pickSlot(Mission::AntiMissile, 1, &mag);
    if (slotIdx < 0 || !mag) return;
    const MissileAmmoType* ammo = mag->getSlotAmmo(slotIdx);
    if (!ammo) return;   // 拦截备弹无 → 不创建批次

    // 拦截请求 = 任务主张（AntiMissile）+ 点名弹种。
    // ★ 引信/导引率/近炸距离不在此处：它们是选中那枚弹的自我描述，发射时由弹自读。
    LaunchCommand base;
    base.missileId = ammo->id;
    base.mission   = Mission::AntiMissile;

    for (auto* t : threats) {
        if (!t->ptr || t->ptr->isDead()) continue;

        if (t->distance < combat.interceptorMinRange_m) continue;

        unsigned long long targetId = t->ptr->getId();

        // 本舰是否已有对此目标的活跃批次？
        auto it = m_batches.find(targetId);
        if (it != m_batches.end() && it->second.isAlive())
            continue;

        if (globalBatchCount(targetId, m_ownerType) >= combat.maxBatchesGlobal)
            continue;

        // 创建新批次
        int id = s_nextBatchId++;
        m_batches.emplace(targetId, FireBatch(id, targetId, combat.batchSize));
        incGlobalBatches(targetId, m_ownerType);

        for (int i = 0; i < combat.batchSize; ++i) {
            LaunchCommand cmd = base;
            cmd.target   = t->ptr;
            cmd.targetId = targetId;   // ★ 记录稳定 ID，消费时校验存活
            cmd.batchId  = id;
            hw.interceptorQueue.push_back(std::move(cmd));
        }
    }
}


const SensorTrack* FireControl::trackFor(unsigned long long missileId) const {
    for (const auto& t : m_trackStore.tracks()) {
        if (t.ptr && t.ptr->getId() == missileId) return &t;
    }
    return nullptr;
}

int FireControl::interceptorCount(unsigned long long missileId) const {
    return globalBatchCount(missileId, m_ownerType) * combat.batchSize;
}


void FireControl::reportASMLaunched(int count) {
    m_pendingASM.remaining -= count;
    if (m_pendingASM.remaining <= 0) {
        m_pendingASM.remaining = 0;
        m_pendingASM.target    = nullptr;
    }
}
