#pragma once
#include "Rocket.h"
#include "../contract/MissileAmmoType.h"
#include "../system/armor/ArmorSystem.h"
#include <SFML/Graphics.hpp>
#include <vector>

class Body;
class ParticleSystem;
class SimpleExhaustRenderer;
class IProjectileSink;

class Missile : public Rocket {
private:
    ArmorSystem m_armor;
    float selfDestructTimer = 0.f; // 燃料耗尽后的自毁计时器
    float m_bodyLength      = 2.f;  // 弹长 (m)，AABB 半宽计算用
    float m_bodyWidth       = 0.2f; // 弹宽 (m)，动能穿甲宽度 (等宽铁柱)
    float m_rcsAngAccel_dps2 = 0.f; // 虚拟 RCS 最大角加速度 (deg/s²)；0 = 瞬时指向
    float m_sideThrust_N   = -1.f;  // 侧推推力 (N)；-1 = 无侧推
    float m_wastedTimer   = 0.f;   // 飞越目标后的计时器 (>3s → 自毁)
    float m_noTargetTimer = 0.f;   // 目标死亡后的计时器 (>3s → 自毁)
    // 发射后到主/侧推发动机点火的统一延迟（秒）；倒计时中只滑行与姿态控制。
    static constexpr float kEngineIgnitionDelay_s = 0.2f;
    float m_engineIgnitionDelay_s = kEngineIgnitionDelay_s;
    // 反舰弹：燃料消耗到该比例时达到目标导引率，之后保持目标导引率。
    static constexpr float kAntiShipFullGainFuelUsed = 0.5f;
    float m_targetNavGain = 2.f;
    float m_initialPropellantMass_kg = 0.f;
    bool  m_destroyed = false;     // 已被摧毁 (isDead() 返回 true)
    bool  m_detonated = false;     // 已起爆（区别于被拦截打爆，见 hasDetonated）
    unsigned long long m_id = 0;   // 稳定唯一 ID（跨帧引用防悬空指针）
    static unsigned long long s_nextId;

public:
    int ownerType;
    // 弹头：指向硬编码表项 Warheads（进程级稳定，不拷贝、无悬空风险）。
    const WarheadDef* m_warhead = nullptr;

    // 制导 & 引信（构造时从弹种快照 —— 弹的自我描述，船不覆盖）
    // ★ 任务（m_mission）是船下发的唯一意图；其余三项是弹自己的性能参数。
    //   碰炸距离全弹统一，用共享常量。
    Body*        m_target         = nullptr;
    Mission      m_mission        = Mission::AntiShip;  // ★ 这一发的任务（决定拦截弹行为）
    bool         m_targetDied     = false;  // cleanup 置位 → Missile::update 3s 自毁
    int          m_batchId        = -1;     // 所属批次 ID（-1 = 不属于批次）
    float        m_navGain        = 2.f;  // 当前 PN 增益；反舰弹随燃料消耗从 0 升至目标值
    FuzeMode     m_fuze           = FuzeMode::Contact;
    float        m_proxFuseDist   = 200.f;
    float        m_contactStandoff = kMissileContactStandoff;
    sf::Vector2f        m_aimPoint;         // 静态飞行方向点
    const sf::Vector2f* m_aimSource = nullptr; // ★ 动态指向源（驾束制导）

    Missile(sf::Vector2f pos, sf::Vector2f vel, int ownerType,
            Body* target,
            const MissileAmmoType& ammo, const LaunchCommand& cmd);

    void update(float deltaTime, sf::Vector2f playerPos);   // 物理阶段：制导/推力/燃料与自毁计时（playerPos 仅供拖尾采样）
    void updateKinematics(float deltaTime); // 帧末：运动学推进 + 弹体/装甲位姿同步
    void destroy();  // 摧毁导弹：破片云 + 设 m_destroyed
    bool isDestroyed()   const { return m_destroyed; }
    /// 本帧是否已【起爆】（碰炸/近炸/驾束引爆）。被拦截打爆(destroy)不算。
    bool hasDetonated()  const { return m_detonated; }
    /// 本发的任务是否为拦截（决定飞越自毁 / 是否成为威胁 / 粒子配色）。
    bool isInterceptor() const { return m_mission == Mission::AntiMissile; }
    unsigned long long getId() const { return m_id; }
    bool isDoomed()      const { return m_targetDied || m_wastedTimer > 0.f; }

    void detonate(const std::vector<ArmorSystem*>& armorTargets,
                  IProjectileSink* projectiles);

    void detonate(sf::Vector2f hitPoint, sf::Vector2f flightDir,
                  const std::vector<ArmorSystem*>& armorTargets,
                  IProjectileSink* projectiles);

    bool resolveProximityFuse(const std::vector<ArmorSystem*>& allTargets,
                              IProjectileSink* projectiles, float dt);

    void setParticles(ParticleSystem* ps) { m_particles = ps; }
    void setExhaustRenderer(SimpleExhaustRenderer* r) { m_exhaust = r; }

    // ── 拖尾采样（纯视觉）：直接存【相对玩家】的位置，覆盖 kTrailWindow_s ──
    //   ★ 采样时就减去玩家位置，渲染时不再加回：拖尾活在玩家的参考系里。
    static constexpr int   kTrailPoints   = 16;
    static constexpr float kTrailWindow_s = 2.0f;                                   // 覆盖时长 (s)
    static constexpr float kTrailInterval_s = kTrailWindow_s / (kTrailPoints - 1);   // 采样间隔 (s)
    int trailCount() const { return m_trailCount; }
    float trailTimer() const { return m_trailTimer; }   // 距上次采样的时间（算点龄用）
    sf::Vector2f trailAt(int i) const;          // 相对玩家（0 = 最旧）

    ArmorSystem& getArmor() { return m_armor; }
    const ArmorSystem& getArmor() const { return m_armor; }
    ArmorSystem* getArmorSystem() override { return &m_armor; }
    const ArmorSystem* getArmorSystem() const override { return &m_armor; }

    bool isDead() const override;
    sf::FloatRect getBounds() const override;

    sf::FloatRect GetSweptAABB(float dt) const;

private:
    // 虚拟 RCS：无外力矩，角加速度解析积分到指定指向
    void updateRcs(float desiredDeg, float dt);

    ParticleSystem* m_particles = nullptr;
    SimpleExhaustRenderer* m_exhaust = nullptr;

    // 拖尾采样环形缓冲（玩家相对坐标，最旧 → 最新，见 appendTrail）
    sf::Vector2f m_trail[kTrailPoints]{};
    int   m_trailCount = 0;      // 已采样点数（≤ kTrailPoints）
    int   m_trailNext  = 0;      // 环形写入位置
    float m_trailTimer = 0.f;    // 距上次采样的累计时间 (s)
};
