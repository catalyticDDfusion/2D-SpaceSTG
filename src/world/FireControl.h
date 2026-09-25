#pragma once
#include "TrackStore.h"
#include "FireBatch.h"
#include "../shipyard/ShipConfig.h"   // CombatDef
#include "../contract/MissileAmmoType.h"   // Mission
#include <SFML/System/Vector2.hpp>
#include <vector>
#include <unordered_map>

class Body;
class Missile;
struct ShipHardware;

// ============================================================
// FireControl — 火控总指挥（每舰一个实例）
// ============================================================
// 职责：
//   1. 维护 TrackStore（威胁航迹，theta-angle 判定）
//   2. CIWS 目标分配（威胁最大且满足严格条件）
//   3. 批次拦截：批次全灭才补发，全局批次数限制
//   4. 对舰导弹 — 玩家手动锁定 + 按预设方案批量投送
//   5. 鼠标制导核弹 — 玩家鼠标指向方向（驾束，无实体目标）
// 交战规则来自 ShipConfig::combat（CombatDef），不再内置硬编码默认值。
// ============================================================

class FireControl {
public:
    // ── 交战规则配置（来自 ShipConfig）──
    CombatDef combat;

    explicit FireControl(int ownerType, const CombatDef& combat = CombatDef{});

    ~FireControl();

    /// 清空全局批次计数（新一局开始时调用，防跨会话泄漏压制拦截）
    static void resetGlobalBatches();

    // ── 手动设定（由 PlayingState/EnemyCmd 调用）──
    void lockShip(Body* ship);
    void unlockShip();
    Body* lockedShip() const { return m_lockedShip; }

    void setNukeAim(sf::Vector2f worldPoint) { m_nukeAim = worldPoint; }
    sf::Vector2f nukeAim() const { return m_nukeAim; }
    const sf::Vector2f* nukeAimSource() const { return &m_nukeAim; }

    // ── 发射触发 ──
    // count <= 0 → 用配置 combat.asmSalvoCount；> 0 → 覆盖（AI 投送节奏，玩家传 0）
    void triggerASM(int count = 0);
    void triggerNuke();

    // ── 每帧评估结果 ──
    struct Orders {
        Missile* ciwsTarget = nullptr;

        bool   launchASM  = false;
        Body*  asmTarget  = nullptr;
        int    asmCount   = 0;

        bool          launchNuke = false;
        sf::Vector2f  nukeAimPoint;
    };

    // 主评估接口：刷新航迹 → 批次管理 → 返回 Orders。
    // ★ 拦截批次直接入 hw.interceptorQueue（高优先级队列），
    //   由任意存活发射管自取发射（互为备份）。
    // ★ 拦截请求只带任务（AntiMissile）；弹种选型与引信/导引率由弹自己提供
    //   （弹种声明了 AntiMissile 才会被选中）。
    Orders evaluate(float dt,
                    const std::list<Missile>& allMissiles,
                    sf::Vector2f hostPos, sf::Vector2f hostVel,
                    ShipHardware& hw);

    void reportASMLaunched(int count);

    /// 更新所有批次状态（扫导弹列表）。必须在 erase 死导弹前调用。
    void updateBatches(const std::list<Missile>& allMissiles);

    /// 清理 TrackStore 中已死亡导弹的航迹
    void cleanupDeadTracks() { m_trackStore.removeDead(); }

    // ── 只读查询（渲染侧）：本舰对某来袭弹的处置结论 ──
    // ★ 键一律用 Missile::getId()（与 FireBatch / s_globalBatches 同口径），
    //   不往外传指针 —— 防悬空/ABA（全 tick 的销毁点都在 render 之前）。
    // ★ 现调现用：数据由本帧 evaluate 产出，render 在同 tick 读，不跨帧存活。

    /// 本舰对某来袭弹的威胁航迹；不在威胁名单 → nullptr。
    /// 航迹上的 ciwsCandidate / ciwsTarget 即本帧的近防炮处置（见 SensorTrack.h）。
    /// 代价：线性查（威胁数是个位数），每帧每枚来袭弹一次。
    const SensorTrack* trackFor(unsigned long long missileId) const;

    /// 本舰已派给某来袭弹的拦截弹发数（0 = 未分配）。
    /// ★ 直接读全局批次表（键 = targetId）折算，不落任何新状态：
    ///   本舰一个 FireControl ⇒ 本舰批次 ≡ 本 ownerType 的全局批次数。
    int interceptorCount(unsigned long long missileId) const;

private:
    int m_ownerType;
    TrackStore m_trackStore;

    Body*        m_lockedShip = nullptr;
    sf::Vector2f m_nukeAim;

    struct PendingSalvo {
        Body* target    = nullptr;
        int   remaining = 0;
    };
    PendingSalvo m_pendingASM;

    bool m_nukePending = false;

    // ── 批次管理（键 = 目标导弹稳定 ID，防 ABA 悬空指针）──
    std::unordered_map<unsigned long long, FireBatch> m_batches;
    static int s_nextBatchId;

    // ── 内部分配逻辑 ──
    Missile* assignCIWS(const std::vector<SensorTrack*>& threats,
                        sf::Vector2f hostPos);
    void assignBatches(const std::vector<SensorTrack*>& threats,
                       const std::list<Missile>& allMissiles,
                       ShipHardware& hw);
};
