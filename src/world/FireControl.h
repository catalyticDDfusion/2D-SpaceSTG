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
    CombatDef combat;

    explicit FireControl(int ownerType, const CombatDef& combat = CombatDef{});

    ~FireControl();

    static void resetGlobalBatches();

    void lockShip(Body* ship);
    void unlockShip();
    Body* lockedShip() const { return m_lockedShip; }

    void setNukeAim(sf::Vector2f worldPoint) { m_nukeAim = worldPoint; }
    sf::Vector2f nukeAim() const { return m_nukeAim; }
    const sf::Vector2f* nukeAimSource() const { return &m_nukeAim; }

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

    void cleanupDeadTracks() { m_trackStore.removeDead(); }

    // ── 只读查询（渲染侧）：本舰对某来袭弹的处置结论 ──
    // ★ 键一律用 Missile::getId()（与 FireBatch / s_globalBatches 同口径），
    //   不往外传指针 —— 防悬空/ABA（全 tick 的销毁点都在 render 之前）。
    // ★ 现调现用：数据由本帧 evaluate 产出，render 在同 tick 读，不跨帧存活。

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

    // 每目标交战账本：水平批次（弹架）+ 斜发批次（1 发）各一
    struct Engagement {
        int horizontalBatchId = -1;
        int inclinedBatchId   = -1;
    };
    std::unordered_map<unsigned long long, Engagement> m_engagements;
    // 批次按 batchId 索引（同一目标可同时有水平 + 斜发两个批次）
    std::unordered_map<int, FireBatch> m_batches;
    static int s_nextBatchId;

    Missile* assignCIWS(const std::vector<SensorTrack*>& threats,
                        sf::Vector2f hostPos);
    void assignInterceptors(const std::vector<SensorTrack*>& threats,
                            ShipHardware& hw);
    bool createHorizontalBatch(Engagement& eng, unsigned long long targetId,
                               Body* target, ShipHardware& hw);
    void createInclinedBatch(Engagement& eng, unsigned long long targetId,
                             Body* target, ShipHardware& hw);
};
