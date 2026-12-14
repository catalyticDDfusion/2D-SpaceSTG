#include "FireControl.h"
#include "../entities/Missile.h"
#include "../shipyard/ShipHardware.h"
#include "../system/weapon/MissileMagazine.h"
#include <algorithm>

// ============================================================
// 全局批次计数器（分阵营）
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

// 帧号（beginFrame 自增）：供下面的"id → 存活弹"索引做惰性重建。
static unsigned long long s_frameNo = 1;

void FireControl::beginFrame() {
    ++s_frameNo;
}

namespace {

// ── 帧级"id → 存活弹"索引 ──
// 目的：把 tgtAlive 之类的判定从【整条导弹表线性找 id】(O(M)) 降成 O(1)。
// ★ 语义与旧的 findLiveMissile 完全一致：id 全局唯一，且查找时再判一次 isDead。
// ★ 指针安全性：帧内不 erase 导弹（erase 只在 entityCleanup 末尾），
//   故同一帧内指针始终有效；跨帧一律重建。
struct LiveMissileTable {
    unsigned long long frame = 0;
    std::unordered_map<unsigned long long, const Missile*> byId;
};
LiveMissileTable s_liveTable;

// 威胁分层（按接近时间）：>10s 水平；2–10s 斜发；<2s 只留近防炮。
constexpr float kRailMaxTime_s = 10.f;
constexpr float kRailMinTime_s = 2.f;
// 已分配水平批次的目标，连线方向加速度超过此值 → 补 1 发斜发。
constexpr float kHighClosingAccel_mps2 = 1000.f;

WeaponGroup groupOfMission(Mission m) {
    return (m == Mission::AntiMissile) ? WeaponGroup::Interceptor : WeaponGroup::AntiShip;
}

const Missile* findLiveMissile(const std::list<Missile>& allMissiles,
                               unsigned long long id) {
    if (id == 0) return nullptr;

    if (s_liveTable.frame != s_frameNo) {
        s_liveTable.frame = s_frameNo;
        s_liveTable.byId.clear();
        s_liveTable.byId.reserve(allMissiles.size() * 2 + 8);
        for (const auto& m : allMissiles) s_liveTable.byId[m.getId()] = &m;
    }

    auto it = s_liveTable.byId.find(id);
    if (it == s_liveTable.byId.end()) return nullptr;
    return it->second->isDead() ? nullptr : it->second;
}

bool targetAlive(const LaunchCommand& c, const std::list<Missile>& allMissiles) {
    if (c.targetId != 0) return findLiveMissile(allMissiles, c.targetId) != nullptr;
    if (c.target) return !c.target->isDead();
    return c.aimSource != nullptr;
}

}  // namespace

FireControl::FireControl(int ownerType, const CombatDef& combat_)
    : combat(combat_)
    , m_ownerType(ownerType)
{
}

FireControl::~FireControl() {
    // 析构时清理本舰所有批次占用的全局计数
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

// 不可发射（能力/库存/目标/模式）的待发条目直接剔除；批次计数随之下降。
void FireControl::cullRack(const std::list<Missile>& allMissiles,
                           const ShipHardware& hw) {
    for (auto it = m_rack.begin(); it != m_rack.end(); ) {
        const LaunchCommand& c = *it;
        const bool fireable =
            c.missileId &&
            hw.modeOf(groupOfMission(c.mission)) != EngageMode::Off &&
            hw.canLaunchType(c.missileId, c.mission) &&
            hw.availableShots(c.missileId) > 0 &&
            targetAlive(c, allMissiles);
        if (fireable) ++it;
        else          it = m_rack.erase(it);
    }
}

void FireControl::clearEngagement(const Batch& b) {
    auto e = m_engagements.find(b.targetId);
    if (e == m_engagements.end()) return;
    if (e->second.horizontalBatchId == b.id) e->second.horizontalBatchId = -1;
    if (e->second.inclinedBatchId   == b.id) e->second.inclinedBatchId   = -1;
    if (e->second.horizontalBatchId < 0 && e->second.inclinedBatchId < 0)
        m_engagements.erase(e);
}

void FireControl::updateBatches(const std::list<Missile>& allMissiles,
                                const ShipHardware& hw) {
    // 本舰无批次：pending/flying 全为 0，下面整段（全表扫描 + 两张哈希表）纯属浪费。
    if (m_batches.empty()) return;

    std::unordered_map<int, int>& pending = m_pendingBuf;
    std::unordered_map<int, int>& flying  = m_flyingBuf;
    pending.clear();
    flying.clear();

    for (const auto& c : m_rack)
        if (c.batchId >= 0) ++pending[c.batchId];
    for (const auto& c : hw.railQueue)
        if (c.batchId >= 0) ++pending[c.batchId];
    for (const auto& r : hw.railLaunchers)
        if (r.hasOrder() && r.order().batchId >= 0)
            ++pending[r.order().batchId];

    for (const auto& m : allMissiles) {
        if (m.m_batchId < 0 || m.isDead() || m.isDoomed()) continue;
        ++flying[m.m_batchId];
    }

    for (auto it = m_batches.begin(); it != m_batches.end(); ) {
        Batch& b = it->second;
        const auto p = pending.find(b.id);
        const auto f = flying.find(b.id);
        b.pending = (p != pending.end()) ? p->second : 0;
        b.fired   = (f != flying.end())   ? f->second : 0;

        const bool tgtAlive = (b.targetId == 0) || findLiveMissile(allMissiles, b.targetId);
        const bool done = !tgtAlive || (b.pending == 0 && b.fired == 0);
        if (!done) { ++it; continue; }

        if (b.horizontal) decGlobalBatches(b.targetId, m_ownerType);
        clearEngagement(b);
        it = m_batches.erase(it);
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

    // 斜发永久报废：作废其待发订单，让批次归零后由水平补位。
    if (!hw.railCanEverFire()) {
        hw.railQueue.clear();
        for (auto& rl : hw.railLaunchers)
            if (rl.hasOrder()) rl.clearOrder();
    }

    cullRack(allMissiles, hw);
    updateBatches(allMissiles, hw);

    orders.ciwsTarget = assignCIWS(threats);
    assignInterceptors(threats, hw);

    if (m_pendingASM.remaining > 0) {
        if (!m_pendingASM.target || m_pendingASM.target->isDead()) {
            m_pendingASM.remaining = 0;
            m_pendingASM.target    = nullptr;
        } else {
            orders.asmQueued = enqueueSalvo(Mission::AntiShip, m_pendingASM.target,
                                            m_pendingASM.remaining, hw);
            m_pendingASM.remaining = 0;
            m_pendingASM.target    = nullptr;
        }
    }

    if (m_nukePending) {
        m_nukePending = false;
        orders.nukeQueued = enqueueNuke(hw);
    }

    return orders;
}

Missile* FireControl::assignCIWS(const std::vector<SensorTrack*>& threats) {
    Missile* target = nullptr;
    for (auto* t : threats) {
        t->ciwsCandidate = false;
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

void FireControl::assignInterceptors(const std::vector<SensorTrack*>& threats,
                                     ShipHardware& hw)
{
    const bool interceptorOn =
        hw.modeOf(WeaponGroup::Interceptor) != EngageMode::Off;
    const bool railReady = !hw.railUnavailable();

    for (auto* t : threats) {
        if (!t->ptr || t->ptr->isDead()) continue;
        t->horizontalAssigned = false;
        t->railAssigned       = false;

        const unsigned long long targetId = t->ptr->getId();
        Engagement& eng = m_engagements[targetId];

        if (eng.horizontalBatchId >= 0 &&
            m_batches.find(eng.horizontalBatchId) == m_batches.end())
            eng.horizontalBatchId = -1;
        if (eng.inclinedBatchId >= 0 &&
            m_batches.find(eng.inclinedBatchId) == m_batches.end())
            eng.inclinedBatchId = -1;

        const bool hasH = eng.horizontalBatchId >= 0;
        const bool hasI = eng.inclinedBatchId   >= 0;
        const float tti = t->timeToClosest;

        if (interceptorOn) {
            if (hasH && !hasI && railReady &&
                tti >= kRailMinTime_s && tti < kRailMaxTime_s &&
                t->aClosing > kHighClosingAccel_mps2) {
                createInclinedBatch(eng, targetId, t->ptr, hw);
            } else if (!hasH && !hasI) {
                if (tti > kRailMaxTime_s) {
                    if (!createHorizontalBatch(eng, targetId, t->ptr, hw) && railReady)
                        createInclinedBatch(eng, targetId, t->ptr, hw);
                } else if (tti >= kRailMinTime_s) {
                    if (!railReady || !createInclinedBatch(eng, targetId, t->ptr, hw))
                        createHorizontalBatch(eng, targetId, t->ptr, hw);
                }
                // < kRailMinTime_s：交给近防炮
            }
        }

        t->horizontalAssigned = eng.horizontalBatchId >= 0;
        t->railAssigned       = eng.inclinedBatchId   >= 0;
    }

    for (auto it = m_engagements.begin(); it != m_engagements.end(); ) {
        if (it->second.horizontalBatchId < 0 && it->second.inclinedBatchId < 0)
            it = m_engagements.erase(it);
        else
            ++it;
    }
}

bool FireControl::createHorizontalBatch(Engagement& eng, unsigned long long targetId,
                                        Body* target, ShipHardware& hw) {
    if (globalBatchCount(targetId, m_ownerType) >= combat.maxBatchesGlobal) return false;

    ShipHardware::AmmoPick pick;
    if (!hw.pickAmmo(Mission::AntiMissile, 1, &pick) || !pick.ammo) return false;

    const MissileAmmoType* ammo = pick.ammo;
    if (!ammo->id) return false;
    if (!hw.canLaunchType(ammo->id, Mission::AntiMissile)) return false;

    const int shots = std::min(std::max(1, combat.batchSize),
                               hw.availableShots(ammo->id));
    if (shots <= 0) return false;

    const int batchId = s_nextBatchId++;
    m_batches.emplace(batchId, Batch{batchId, targetId, true, shots, 0});
    eng.horizontalBatchId = batchId;
    incGlobalBatches(targetId, m_ownerType);

    for (int i = 0; i < shots; ++i) {
        LaunchCommand cmd;
        cmd.target    = target;
        cmd.targetId  = targetId;
        cmd.mission   = Mission::AntiMissile;
        cmd.missileId = ammo->id;
        cmd.batchId   = batchId;
        m_rack.push_back(cmd);
    }
    return true;
}

bool FireControl::createInclinedBatch(Engagement& eng, unsigned long long targetId,
                                      Body* target, ShipHardware& hw) {
    if (hw.railUnavailable()) return false;

    const int batchId = s_nextBatchId++;
    m_batches.emplace(batchId, Batch{batchId, targetId, false, 1, 0});
    eng.inclinedBatchId = batchId;

    LaunchCommand cmd;
    cmd.target   = target;
    cmd.targetId = targetId;
    cmd.mission  = Mission::AntiMissile;
    cmd.batchId  = batchId;
    hw.railQueue.push_back(cmd);
    return true;
}

bool FireControl::enqueueSalvo(Mission mission, Body* target, int count,
                               ShipHardware& hw) {
    if (!target || target->isDead() || count <= 0) return false;

    ShipHardware::AmmoPick pick;
    if (!hw.pickAmmo(mission, 1, &pick) || !pick.ammo) return false;

    const MissileAmmoType* ammo = pick.ammo;
    if (!ammo->id) return false;
    if (!hw.canLaunchType(ammo->id, mission)) return false;

    const int shots = std::min(count, hw.availableShots(ammo->id));
    // 一次齐射 = 一个批次：同批导弹共享 batchId（核弹头弹种据此连锁引爆）。
    const int batchId = s_nextBatchId++;
    for (int i = 0; i < shots; ++i) {
        LaunchCommand cmd;
        cmd.target    = target;
        cmd.mission   = mission;
        cmd.missileId = ammo->id;
        cmd.batchId   = batchId;
        m_rack.push_back(cmd);
    }
    return shots > 0;
}

bool FireControl::enqueueNuke(ShipHardware& hw) {
    // 弹种来源 = 弹架/垂发里的核弹头弹种（不再绑死"驾束弹架"）；发射由水平管或垂发承接。
    const MissileAmmoType* ammo = hw.findNukeAmmo();
    if (!ammo || !ammo->id) return false;
    if (!hw.canLaunchType(ammo->id, Mission::AntiShip)) return false;
    if (hw.availableShots(ammo->id) <= 0) return false;

    LaunchCommand cmd;
    cmd.mission   = Mission::AntiShip;
    cmd.missileId = ammo->id;
    cmd.aimSource = &m_nukeAim;
    m_rack.push_back(cmd);
    return true;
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
    for (const int id : {e->second.horizontalBatchId, e->second.inclinedBatchId}) {
        auto b = m_batches.find(id);
        if (b != m_batches.end()) n += b->second.pending + b->second.fired;
    }
    return n;
}
