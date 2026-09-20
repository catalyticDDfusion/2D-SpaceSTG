#pragma once
#include "Rocket.h"
#include "../contract/MissileAmmoType.h"
#include "../system/armor/ArmorSystem.h"
#include <SFML/Graphics.hpp>
#include <vector>
#include <list>
#include <memory>

class Body;
class ParticleSystem;
class SimpleExhaustRenderer;
class Warhead;

class Missile : public Rocket {
private:
    sf::CircleShape shape;
    ArmorSystem m_armor;
    float selfDestructTimer = 0.f; // 燃料耗尽后的自毁计时器
    float m_bodyLength      = 2.f;  // 弹长 (m)，AABB 半宽计算用
    float m_bodyWidth       = 0.2f; // 弹宽 (m)，动能穿甲宽度 (等宽铁柱)
    float m_wastedTimer   = 0.f;   // 飞越目标后的计时器 (>3s → 自毁)
    float m_noTargetTimer = 0.f;   // 目标死亡后的计时器 (>3s → 自毁)
    bool  m_isInterceptor = false; // 是否为拦截弹 (动能弹头)
    bool  m_destroyed = false;     // 已被摧毁 (isDead() 返回 true)
    unsigned long long m_id = 0;   // 稳定唯一 ID（跨帧引用防悬空指针）
    static unsigned long long s_nextId;

public:
    int ownerType;
    // ★ 导弹自持的战斗部实例（构造时由弹种 warheadDef 自造）。引爆经 detonate()。
    std::unique_ptr<Warhead> m_warhead;

    // 制导 & 引信（构造时从 LaunchCommand 快照，挂载后冻结）
    // ★ 前三项由 cmd 层下发（ShipCommand::MissileTuning），此处的默认值仅为占位 ——
    //   Missile 构造一律从 cmd 覆盖。碰炸距离全弹统一，用共享常量。
    Body*        m_target         = nullptr;
    bool         m_targetDied     = false;  // cleanup 置位 → Missile::update 3s 自毁
    int          m_batchId        = -1;     // 所属 FireBatch ID（-1 = 不属于批次）
    float        m_navGain        = 2.f;
    FuzeMode     m_fuze           = FuzeMode::Proximity;
    float        m_proxFuseDist   = 200.f;
    float        m_contactStandoff = kMissileContactStandoff;
    sf::Vector2f        m_aimPoint;         // 静态飞行方向点
    const sf::Vector2f* m_aimSource = nullptr; // ★ 动态指向源（驾束制导）

    // 构造：弹种 + 发射指令
    Missile(sf::Vector2f pos, sf::Vector2f vel, int ownerType,
            Body* target,
            const MissileAmmoType& ammo, const LaunchCommand& cmd);

    // ★ 出线析构：m_warhead 是 unique_ptr<Warhead>，需在此处可见完整类型
    //   （Warhead 前向声明于本头，实现见 Missile.cpp）。
    ~Missile();

    void update(float deltaTime);           // 物理阶段：制导/推力/燃料与自毁计时
    void updateKinematics(float deltaTime); // 帧末：运动学推进 + 弹体/装甲位姿同步
    void draw(sf::RenderWindow& window) const;
    void destroy();  // 摧毁导弹：破片云 + 设 m_destroyed
    bool isDestroyed()   const { return m_destroyed; }
    bool isInterceptor() const { return m_isInterceptor; }
    unsigned long long getId() const { return m_id; }
    bool isDoomed()      const { return m_targetDied || m_wastedTimer > 0.f; }

    /// 引爆：委托给战斗部（战斗部自内置伤害+视听）
    /// ★ m_warhead 由导弹自持（构造时从弹种 warheadDef 自造），随导弹销毁——
    ///   无跨容器裸指针，彻底消除"发射舰已毁仍引爆其战斗部"的 use-after-free。
    void detonate(const std::vector<ArmorSystem*>& allTargets,
                  std::list<Missile>& missiles);

    /// ★ 近炸引信（自决）：读距目标中心距离，进入空爆半径则自行引爆（airburst）。
    /// 导弹自己负责近炸判定，不依赖外部甲片几何模块（碰炸才委托板级求交）。
    /// allTargets/missiles 仅用于施加爆炸伤害；dt 用于外推本 tick 末将要执行的那一步位移。
    /// 动能弹头不近炸（碰炸蜕皮走弹射物管线）。
    bool resolveProximityFuse(const std::vector<ArmorSystem*>& allTargets,
                              std::list<Missile>& missiles, float dt);

    void setParticles(ParticleSystem* ps) { m_particles = ps; }
    void setExhaustRenderer(SimpleExhaustRenderer* r) { m_exhaust = r; }

    ArmorSystem& getArmor() { return m_armor; }
    const ArmorSystem& getArmor() const { return m_armor; }
    ArmorSystem* getArmorSystem() override { return &m_armor; }
    const ArmorSystem* getArmorSystem() const override { return &m_armor; }

    bool isDead() const override;
    sf::FloatRect getBounds() const override;
    float getBodyWidth() const { return m_bodyWidth; }   // ★ 动能穿甲宽度 (等宽铁柱)

    sf::FloatRect GetSweptAABB(float dt) const;

private:
    ParticleSystem* m_particles = nullptr;
    SimpleExhaustRenderer* m_exhaust = nullptr;
};
