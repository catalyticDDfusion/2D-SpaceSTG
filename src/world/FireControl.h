#pragma once
#include "TrackStore.h"
#include <SFML/System/Vector2.hpp>
#include <vector>

class Body;
class Missile;

// ============================================================
// FireControl — 火控总指挥（每舰一个实例）
// ============================================================
// 职责：
//   1. 维护 TrackStore（来袭导弹航迹）
//   2. CIWS 目标自动分配（按 timeToImpact 优先）
//   3. 动能拦截器目标自动分配（按比例多拦一）
//   4. 对舰导弹 — 玩家手动锁定 + 按预设方案批量投送
//   5. 核拦截弹 — 玩家手动指向方向
//
// 玩家通过 PlayingState 调用 lockShip/setNukeAim 设定目标，
// 通过 C/V 键触发发射（经 ShipCommand → triggerASM/triggerNuke）。
// 每帧 ShipPlayer/ShipEnemy 调用 evaluate() 获取 Orders 执行。
// ============================================================

class FireControl {
public:
    // ── 交战规则配置（可通过 UI 调整）──
    struct Config {
        // 对舰导弹
        int   asmSalvoCount    = 4;       // 每次 C 键发射几发
        // 动能拦截器
        int   kineticPerTarget  = 2;      // 每个来袭导弹分配几个拦截器
        int   kineticMaxPerWave = 8;      // 单轮最大拦截数
        float kineticMinRange   = 300.f;  // 最小拦截距离
        float kineticMaxRange   = 3000.f; // 最大拦截距离
        // CIWS
        float ciwsMaxRange     = 800.f;   // CIWS 最大拦截距离
    };

    Config cfg;

    explicit FireControl(int ownerType);

    // ── 手动设定（由 PlayingState/EnemyCmd 调用）──
    void lockShip(Body* ship);
    void unlockShip();
    Body* lockedShip() const { return m_lockedShip; }

    void setNukeAim(sf::Vector2f worldPoint) { m_nukeAim = worldPoint; }
    sf::Vector2f nukeAim() const { return m_nukeAim; }

    // ── 发射触发（由 ShipPlayer/ShipEnemy 根据 ShipCommand 调用）──
    void triggerASM();       // C 键 → 对舰导弹
    void triggerNuke();      // V 键 → 核拦截弹

    // ── 每帧评估结果 ──
    struct Orders {
        // CIWS
        Missile* ciwsTarget = nullptr;

        // 动能拦截器：每个元素 = 一发拦截弹的目标
        std::vector<Missile*> kineticTargets;

        // 对舰导弹（本帧待发射）
        bool   launchASM  = false;
        Body*  asmTarget  = nullptr;
        int    asmCount   = 0;

        // 核拦截弹
        bool          launchNuke = false;
        sf::Vector2f  nukeAimPoint;
    };

    // 主评估接口：刷新航迹 → 评估威胁 → 分配武器 → 返回 Orders
    Orders evaluate(float dt,
                    const std::list<Missile>& allMissiles,
                    sf::Vector2f hostPos, sf::Vector2f hostVel,
                    int availableMissiles);

    // ── 发射反馈（ShipPlayer 执行后回报实际发射数量）──
    void reportASMLaunched(int count);
    void reportKineticLaunched(int count);

    // 查询
    const TrackStore& trackStore() const { return m_trackStore; }
    TrackStore& trackStore() { return m_trackStore; }

private:
    int m_ownerType;
    TrackStore m_trackStore;

    // 手动锁定
    Body*        m_lockedShip = nullptr;
    sf::Vector2f m_nukeAim;

    // 待发射对舰导弹（跨帧消耗）
    struct PendingSalvo {
        Body* target    = nullptr;
        int   remaining = 0;
    };
    PendingSalvo m_pendingASM;

    // 核拦截弹待发射（单发边沿触发，不需要跨帧）
    bool m_nukePending = false;

    // ── 内部分配逻辑 ──
    Missile* assignCIWS(const std::vector<SensorTrack*>& threats,
                        sf::Vector2f hostPos);
    std::vector<Missile*> assignKinetic(const std::vector<SensorTrack*>& threats,
                                         sf::Vector2f hostPos,
                                         int& availableMissiles);
};
