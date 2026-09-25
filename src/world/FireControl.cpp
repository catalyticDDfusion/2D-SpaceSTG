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

// ============================================================
// 静态 ID 计数器
// ============================================================
int FireControl::s_nextBatchId = 1;

// ============================================================
// 构造 / 析构
// ============================================================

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

void FireControl::triggerASM(int count) {
    if (!m_lockedShip || m_lockedShip->isDead()) return;
    if (m_pendingASM.remaining > 0) return;

    m_pendingASM.target    = m_lockedShip;
    m_pendingASM.remaining = (count > 0) ? count : combat.asmSalvoCount;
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
            decGlobalBatches(it->second.targetId, m_ownerType);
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
    ShipHardware& hw)
{
    (void)dt;
    Orders orders;

    // ── 1. 刷新航迹 ──
    m_trackStore.refresh(allMissiles, m_ownerType, hostPos, hostVel, combat.phi);
    m_trackStore.removeDead();
    const auto& threats = m_trackStore.threatsByTTI();

    // ── 2. 更新已有批次，清理死批次 ──
    updateBatches(allMissiles);

    // ── 3. CIWS 分配 ──
    orders.ciwsTarget = assignCIWS(threats, hostPos);

    // ── 4. 批次拦截器分配（→ 共享拦截队列，发射管自取）──
    assignBatches(threats, allMissiles, hw);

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

    // ── 6. 鼠标制导核弹（非拦截弹；指向点来自鼠标，见 FireControl::nukeAim）──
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
    // ★ 这里同时是「近防炮处置结论」的唯一写点（渲染侧只读）：
    //   遍历时先清零、再按门限打候选标记，故别处不需要维护它。
    // ★ 返回值与旧版逐条提前 return 完全一致（= 第一个通过者），行为不变；
    //   之所以走完整个列表，是为了把「近防炮威胁名单」完整标出来。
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

// ============================================================
// assignBatches — 批次分配（按批次计数，非单发计数）
// ============================================================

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

        // ── 近界：来袭弹已近于此距离 → 不新建批次 ──
        // 拦截弹来不及转向/起爆，放了是白扔；近界内交给 CIWS + 装甲。
        // 只挡新建批次：已入队订单照发（下单时合法），避免"撤单"式浪费。
        if (t->distance < combat.interceptorMinRange_m) continue;

        unsigned long long targetId = t->ptr->getId();

        // 本舰是否已有对此目标的活跃批次？
        auto it = m_batches.find(targetId);
        if (it != m_batches.end() && it->second.isAlive())
            continue;

        // 全局批次数是否已达上限？
        if (globalBatchCount(targetId, m_ownerType) >= combat.maxBatchesGlobal)
            continue;

        // 创建新批次
        int id = s_nextBatchId++;
        m_batches.emplace(targetId, FireBatch(id, targetId, combat.batchSize));
        incGlobalBatches(targetId, m_ownerType);

        // 批次展开为 N 个请求入共享拦截队列（发射管自取）
        for (int i = 0; i < combat.batchSize; ++i) {
            LaunchCommand cmd = base;
            cmd.target   = t->ptr;
            cmd.targetId = targetId;   // ★ 记录稳定 ID，消费时校验存活
            cmd.batchId  = id;
            hw.interceptorQueue.push_back(std::move(cmd));
        }
    }
}

// ============================================================
// 只读查询（渲染侧）
// ============================================================

const SensorTrack* FireControl::trackFor(unsigned long long missileId) const {
    // 航迹由本帧 evaluate 刷新；render 之前唯一的 free 点是 entityCleanup 的
    // world.missiles.remove_if，而它之前已跑 cleanupDeadTracks
    // → render 时残留航迹的 ptr 必定指向存活弹（本查询也只读 flags，不碰 ptr 内容）。
    for (const auto& t : m_trackStore.tracks()) {
        if (t.ptr && t.ptr->getId() == missileId) return &t;
    }
    return nullptr;
}

int FireControl::interceptorCount(unsigned long long missileId) const {
    // 批次数 → 发数：一个批次发射 batchSize 发（见 assignBatches）
    return globalBatchCount(missileId, m_ownerType) * combat.batchSize;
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
