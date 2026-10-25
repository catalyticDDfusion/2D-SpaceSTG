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
        if (kv.second.horizontal) decGlobalBatches(kv.second.targetId, m_ownerType);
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
            if (it->second.horizontal)
                decGlobalBatches(it->second.targetId, m_ownerType);
            auto e = m_engagements.find(it->second.targetId);
            if (e != m_engagements.end()) {
                if (e->second.horizontalBatchId == it->first) e->second.horizontalBatchId = -1;
                if (e->second.inclinedBatchId   == it->first) e->second.inclinedBatchId   = -1;
            }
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
    Orders orders;

    m_trackStore.refresh(allMissiles, m_ownerType, hostPos, hostVel, combat.phi, dt);
    m_trackStore.removeDead();
    const auto& threats = m_trackStore.threatsByTTI();

    updateBatches(allMissiles);

    orders.ciwsTarget = assignCIWS(threats, hostPos);

    assignInterceptors(threats, hw);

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


namespace {
// 分层门限（按接近时间）：>10s 水平；2–10s 斜发；<2s 只留近防炮。
constexpr float kRailMaxTime_s = 10.f;
constexpr float kRailMinTime_s = 2.f;
// 已分配水平批次的目标，连线方向加速度超过此值 → 补 1 发斜发。
constexpr float kHighClosingAccel_mps2 = 1000.f;
}  // namespace

bool FireControl::createHorizontalBatch(Engagement& eng, unsigned long long targetId,
                                        Body* target, ShipHardware& hw) {
    MissileMagazine* mag = nullptr;
    const int slotIdx = hw.pickSlot(Mission::AntiMissile, 1, &mag);
    if (slotIdx < 0 || !mag) return false;   // 无拦截备弹 → 该目标没有水平层
    const MissileAmmoType* ammo = mag->getSlotAmmo(slotIdx);
    if (!ammo) return false;
    if (globalBatchCount(targetId, m_ownerType) >= combat.maxBatchesGlobal) return false;

    const int count = (combat.batchSize > 0) ? combat.batchSize : 1;
    const int batchId = s_nextBatchId++;
    m_batches.emplace(batchId, FireBatch(batchId, targetId, count, true));
    eng.horizontalBatchId = batchId;
    incGlobalBatches(targetId, m_ownerType);

    LaunchCommand base;
    base.missileId = ammo->id;
    base.mission   = Mission::AntiMissile;
    for (int i = 0; i < count; ++i) {
        LaunchCommand cmd = base;
        cmd.target   = target;
        cmd.targetId = targetId;
        cmd.batchId  = batchId;
        hw.interceptorQueue.push_back(std::move(cmd));
    }
    return true;
}

void FireControl::createInclinedBatch(Engagement& eng, unsigned long long targetId,
                                      Body* target, ShipHardware& hw) {
    const int batchId = s_nextBatchId++;
    m_batches.emplace(batchId, FireBatch(batchId, targetId, 1, false));
    eng.inclinedBatchId = batchId;

    // 斜发订单不带 missileId：发射架用自身弹种；水平帮忙时用弹架 pickSlot
    LaunchCommand cmd;
    cmd.target   = target;
    cmd.targetId = targetId;
    cmd.mission  = Mission::AntiMissile;
    cmd.batchId  = batchId;
    hw.railQueue.push_back(std::move(cmd));
}

void FireControl::assignInterceptors(
    const std::vector<SensorTrack*>& threats,
    ShipHardware& hw)
{
    const bool interceptorOn =
        hw.modeOf(WeaponGroup::Interceptor) != EngageMode::Off;
    const bool anySystem = hw.interceptorSystemAvailable();

    for (auto* t : threats) {
        if (!t->ptr || t->ptr->isDead()) continue;
        t->horizontalAssigned = false;
        t->railAssigned       = false;

        const unsigned long long targetId = t->ptr->getId();
        Engagement& eng = m_engagements[targetId];

        // 批次已由 updateBatches 擦除；这里只做防御性清 id
        if (eng.horizontalBatchId >= 0 &&
            m_batches.find(eng.horizontalBatchId) == m_batches.end())
            eng.horizontalBatchId = -1;
        if (eng.inclinedBatchId >= 0 &&
            m_batches.find(eng.inclinedBatchId) == m_batches.end())
            eng.inclinedBatchId = -1;

        const bool hasH = eng.horizontalBatchId >= 0;
        const bool hasI = eng.inclinedBatchId   >= 0;

        if (hasH && !hasI && interceptorOn && anySystem &&
            t->timeToClosest >= kRailMinTime_s &&
            t->timeToClosest <  kRailMaxTime_s &&
            t->aClosing > kHighClosingAccel_mps2) {
            // 唯一的高加速补发条件：水平在飞，但目标收得太快，补 1 发斜发
            createInclinedBatch(eng, targetId, t->ptr, hw);
        } else if (!hasH && !hasI) {
            // 首次出现 / 批次失败后：按当前接近时间选层
            if (!anySystem) continue;
            if (t->timeToClosest > kRailMaxTime_s) {
                if (interceptorOn) createHorizontalBatch(eng, targetId, t->ptr, hw);
            } else if (t->timeToClosest >= kRailMinTime_s) {
                if (interceptorOn) createInclinedBatch(eng, targetId, t->ptr, hw);
            }
            // < 2s：不进导弹账本，交给近防炮
        }

        t->horizontalAssigned = eng.horizontalBatchId >= 0;
        t->railAssigned       = eng.inclinedBatchId   >= 0;
    }

    // 无任何批次的账本不保留
    for (auto it = m_engagements.begin(); it != m_engagements.end(); ) {
        if (it->second.horizontalBatchId < 0 && it->second.inclinedBatchId < 0)
            it = m_engagements.erase(it);
        else
            ++it;
    }
}


const SensorTrack* FireControl::trackFor(unsigned long long missileId) const {
    for (const auto& t : m_trackStore.tracks()) {
        if (t.ptr && t.ptr->getId() == missileId) return &t;
    }
    return nullptr;
}

int FireControl::interceptorCount(unsigned long long missileId) const {
    auto e = m_engagements.find(missileId);
    if (e == m_engagements.end()) return 0;
    int n = 0;
    auto add = [&](int batchId, int count) {
        auto b = m_batches.find(batchId);
        if (b != m_batches.end() && b->second.isAlive()) n += count;
    };
    add(e->second.horizontalBatchId, (combat.batchSize > 0) ? combat.batchSize : 1);
    add(e->second.inclinedBatchId, 1);
    return n;
}


void FireControl::reportASMLaunched(int count) {
    m_pendingASM.remaining -= count;
    if (m_pendingASM.remaining <= 0) {
        m_pendingASM.remaining = 0;
        m_pendingASM.target    = nullptr;
    }
}
