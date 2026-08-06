#pragma once
#include "Rocket.h"
#include "../system/weapon/MissileAmmoType.h"
#include "../system/armor/ArmorSystem.h"
#include <SFML/Graphics.hpp>
#include <vector>
#include <list>

class Body;
class ParticleSystem;
class SimpleExhaustRenderer;
class Warhead;
class warHeadExplosion;

class Missile : public Rocket {
private:
    sf::CircleShape shape;
    ArmorSystem m_armor;
    float selfDestructTimer = 0.f; // 燃料耗尽后的自毁计时器
    float m_bodyLength      = 2.f;  // 弹长 (m)，AABB 半宽计算用
    float m_wastedTimer   = 0.f;   // 飞越目标后的计时器 (>3s → 自毁)
    float m_noTargetTimer = 0.f;   // 目标死亡后的计时器 (>3s → 自毁)
    bool  m_isInterceptor = false; // 是否为拦截弹 (动能弹头)
    bool  m_destroyed = false;     // 已被摧毁 (isDead() 返回 true)
    unsigned long long m_id = 0;   // 稳定唯一 ID（跨帧引用防悬空指针）
    static unsigned long long s_nextId;

public:
    int ownerType;
    float nagvF;
    const Warhead* m_warhead = nullptr;

    // 制导 & 引信
    Body*        m_target         = nullptr;
    bool         m_targetDied     = false;  // cleanup 置位 → Missile::update 3s 自毁
    int          m_batchId        = -1;     // 所属 FireBatch ID（-1 = 不属于批次）
    GuidanceMode m_guidance       = GuidanceMode::ImprovedPN;
    float        m_navGain        = 5.f;
    FuzeMode     m_fuze           = FuzeMode::Proximity;
    float        m_proxFuseDist   = 200.f;
    float        m_contactStandoff = 10.f;
    sf::Vector2f m_prevPos;
    sf::Vector2f        m_aimPoint;         // 静态飞行方向点
    const sf::Vector2f* m_aimSource = nullptr; // ★ 动态指向源（驾束制导）

    // 新构造：弹种 + 发射指令
    Missile(sf::Vector2f pos, sf::Vector2f vel, int ownerType,
            Body* target,
            const MissileAmmoType& ammo, const LaunchCommand& cmd);

    void update(float deltaTime) override;
    void draw(sf::RenderWindow& window) const;
    void takeDamage(float damage);
    void destroy();  // 摧毁导弹：破片云 + 设 m_destroyed
    bool isDestroyed()   const { return m_destroyed; }
    bool isInterceptor() const { return m_isInterceptor; }
    unsigned long long getId() const { return m_id; }
    bool isDoomed()      const { return m_targetDied || m_wastedTimer > 0.f; }

    /// 引爆：委托给战斗部
    warHeadExplosion detonate(const std::vector<ArmorSystem*>& allTargets,
                               std::list<Missile>& missiles);

    void setParticles(ParticleSystem* ps) { m_particles = ps; }
    void setExhaustRenderer(SimpleExhaustRenderer* r) { m_exhaust = r; }

    ArmorSystem& getArmor() { return m_armor; }
    const ArmorSystem& getArmor() const { return m_armor; }
    ArmorSystem* getArmorSystem() override { return &m_armor; }
    const ArmorSystem* getArmorSystem() const override { return &m_armor; }

    bool isDead() const override;
    sf::FloatRect getBounds() const override;

    sf::FloatRect GetSweptAABB(float dt) const;
    sf::Vector2f getPrevPosition() const { return m_prevPos; }

private:
    ParticleSystem* m_particles = nullptr;
    SimpleExhaustRenderer* m_exhaust = nullptr;
};

class warHeadExplosion {
public:
    sf::Vector2f position;
    sf::Vector2f velocity;
    sf::CircleShape shape;
    float damageFalloff;
    float timer;
    float maxTime;

    warHeadExplosion(sf::Vector2f pos, sf::Vector2f vel, float maxRadius, float damageFalloff);
    void update(float deltaTime);
    void draw(sf::RenderWindow& window) const;
    bool isDead() const;
};
