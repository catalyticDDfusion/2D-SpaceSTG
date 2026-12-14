#pragma once
#include "TrackStore.h"
#include "../shipyard/ShipConfig.h"   // CombatDef
#include "../contract/MissileAmmoType.h"   // Mission / LaunchCommand
#include <SFML/System/Vector2.hpp>
#include <deque>
#include <list>
#include <unordered_map>
#include <vector>

class Body;
class Missile;
struct ShipHardware;

// ============================================================
// FireControl — 火控（每舰一个实例）
// ============================================================
// 目标跟踪 / 交战批次 / 待发架。倾斜与水平分开记账；批次只计发数不记弹种。
// ============================================================

class FireControl {
public:
    CombatDef combat;

    explicit FireControl(int ownerType, const CombatDef& combat = CombatDef{});

    ~FireControl();

    static void resetGlobalBatches();
    // 帧号自增：让"id → 存活弹"索引按帧惰性重建（每帧最多重建一次，全舰共享）。
    static void beginFrame();

    void lockShip(Body* ship);
    void unlockShip();
    Body* lockedShip() const { return m_lockedShip; }

    void setNukeAim(sf::Vector2f worldPoint) { m_nukeAim = worldPoint; }
    sf::Vector2f nukeAim() const { return m_nukeAim; }

    void triggerASM(int count = 0);
    void triggerNuke();

    // ── 每帧评估结果 ──
    struct Orders {
        Missile* ciwsTarget = nullptr;

        bool asmQueued  = false;   // 本帧反舰弹已入待发架
        bool nukeQueued = false;   // 本帧核弹已入待发架
    };

    // 主评估接口：剔除待发架 → 结算批次 → 分配拦截批次 → 下发反舰/核弹。
    Orders evaluate(float dt,
                    const std::list<Missile>& allMissiles,
                    sf::Vector2f hostPos, sf::Vector2f hostVel,
                    ShipHardware& hw);

    // ── 待发架（火控分配/剔除，水平发射管消费）──
    std::deque<LaunchCommand>&       pendingRack()       { return m_rack; }
    const std::deque<LaunchCommand>& pendingRack() const { return m_rack; }

    // 刷新批次计数/结束批次；必须在 erase 死导弹前调用。
    void updateBatches(const std::list<Missile>& allMissiles, const ShipHardware& hw);

    void cleanupDeadTracks() { m_trackStore.removeDead(); }

    // ── 只读查询（渲染侧）：本舰对某来袭弹的处置结论 ──
    const SensorTrack* trackFor(unsigned long long missileId) const;
    int interceptorCount(unsigned long long missileId) const;   // 待发 + 在飞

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

    std::deque<LaunchCommand> m_rack;

    struct Batch {
        int  id            = -1;
        unsigned long long targetId = 0;
        bool horizontal    = false;
        int  pending       = 0;   // 待发架中属于本批次的条目数
        int  fired         = 0;   // 在飞（未失效）的批次导弹数
    };

    // 每目标交战账本：水平批次 + 斜发批次各一
    struct Engagement {
        int horizontalBatchId = -1;
        int inclinedBatchId   = -1;
    };
    std::unordered_map<unsigned long long, Engagement> m_engagements;
    std::unordered_map<int, Batch> m_batches;
    static int s_nextBatchId;

    // 批次聚合的复用缓冲（避免每舰每帧两次调用各新建两个哈希表）
    std::unordered_map<int, int> m_pendingBuf;
    std::unordered_map<int, int> m_flyingBuf;

    void cullRack(const std::list<Missile>& allMissiles, const ShipHardware& hw);
    void clearEngagement(const Batch& b);

    Missile* assignCIWS(const std::vector<SensorTrack*>& threats);
    void assignInterceptors(const std::vector<SensorTrack*>& threats,
                            ShipHardware& hw);
    bool createHorizontalBatch(Engagement& eng, unsigned long long targetId,
                               Body* target, ShipHardware& hw);
    bool createInclinedBatch(Engagement& eng, unsigned long long targetId,
                             Body* target, ShipHardware& hw);
    bool enqueueSalvo(Mission mission, Body* target, int count, ShipHardware& hw);
    bool enqueueNuke(ShipHardware& hw);
};
