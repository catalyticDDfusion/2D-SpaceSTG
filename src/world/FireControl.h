#pragma once
#include "TrackStore.h"
#include "FireBatch.h"
#include <SFML/System/Vector2.hpp>
#include <vector>
#include <unordered_map>

class Body;
class Missile;
class MissileLauncher;

// ============================================================
// FireControl — 火控总指挥（每舰一个实例）
// ============================================================
// 职责：
//   1. 维护 TrackStore（威胁航迹，theta-angle 判定）
//   2. CIWS 目标分配（威胁最大且满足严格条件）
//   3. 批次拦截：批次全灭才补发，全局批次数限制
//   4. 对舰导弹 — 玩家手动锁定 + 按预设方案批量投送
//   5. 核拦截弹 — 玩家手动指向方向
// ============================================================

class FireControl {
public:
    // ── 交战规则配置 ──
    struct Config {
        float phi              = 0.2f;  // 威胁判定角度 (rad)
        float ciwsMaxTime      = 4.f;   // CIWS 最大迎击时间 (s)

        // 对舰导弹
        int   asmSalvoCount    = 4;

        // 批次拦截
        int   maxBatchesPerShip  = 1;   // 单舰对单目标最大批次数
        int   maxBatchesGlobal   = 2;   // 全阵营对单目标最大批次数
        int   batchSize          = 2;   // 每批次拦截弹发数
    };

    Config cfg;

    explicit FireControl(int ownerType);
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
    void triggerASM();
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

    // 主评估接口：刷新航迹 → 批次管理 → 返回 Orders
    Orders evaluate(float dt,
                    const std::list<Missile>& allMissiles,
                    sf::Vector2f hostPos, sf::Vector2f hostVel,
                    MissileLauncher* kineticLauncher);

    void reportASMLaunched(int count);

    /// 更新所有批次状态（扫导弹列表）。必须在 erase 死导弹前调用。
    void updateBatches(const std::list<Missile>& allMissiles);

    /// 清理 TrackStore 中已死亡导弹的航迹
    void cleanupDeadTracks() { m_trackStore.removeDead(); }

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
                       MissileLauncher& launcher);
};
