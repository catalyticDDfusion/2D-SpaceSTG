#pragma once
#include "Body.h"
#include "../system/armor/ArmorSystem.h"
#include "../world/FireControl.h"
#include "../cmd/ShipCommand.h"
#include "../ui/core/TelemetrySnapshot.h"
#include "../shipyard/ShipConfig.h"
#include "../shipyard/ShipHardware.h"
#include "../world/Nagv.h"            // EnemyNavParams
#include <SFML/Graphics.hpp>
#include <vector>
#include <list>

class Bullet;
class Missile;
class ShipPlayer;
class ParticleSystem;
class SimpleExhaustRenderer;

// ============================================================
// ShipEnemy — 敌舰 (执行层)
// ============================================================
// 职责: 接收 ShipCommand → 验证 → 执行 → 产出 TelemetrySnapshot。
// AI 决策在 EnemyCmd 完成。
// 子系统模块由 ShipHardware 装配器从 ShipConfig 生成，
// 武器绑定装甲模块 → 可被摧毁。
// ★ 推进: 不继承 Rocket（那是"本身就是火箭"的实体用的），
//   直接挂 Body，复用顶层自由函数 ApplyRocketThrust 施加
//   化学/核热推力（参数从引擎模块读），公式与 Rocket 无漂移。
// ============================================================

class ShipEnemy : public Body {
public:
    ShipEnemy(const ShipConfig& cfg, sf::Vector2f pos, sf::Vector2f vel);

    // ── 核心新接口 ──
    std::vector<TelemetrySnapshot::Feedback>
        executeCommand(const ShipCommand& cmd, float dt,
                       std::vector<Bullet>& bullets,
                       std::list<Missile>& missiles,
                       int& bulletId,
                       const ShipPlayer* player = nullptr);
    TelemetrySnapshot snapshot() const;
    ShipCapabilities  getCapabilities() const { return m_hardware.installedCaps; }

    // ── 物理更新 ──
    void updatePhysics(float dt);

    // ── 渲染 ──
    void draw(sf::RenderWindow& window);

    // ── 查询 ──
    bool  isDead() const override;
    sf::FloatRect getBounds() const override { return armor.GetAABB(); }
    sf::FloatRect getHullAABB() const { return armor.GetAABB(); }
    ArmorSystem* getArmorSystem() override { return &armor; }
    const ArmorSystem* getArmorSystem() const override { return &armor; }
    float getBulletSpeed() const;

    // ── 公开子系统 ──
    ArmorSystem armor;

    // ── 火控 ──
    FireControl& fireControl() { return m_fireControl; }

    // ── 粒子 / 尾焰 ──
    void setParticles(ParticleSystem* ps) { m_particles = ps; }
    void setExhaustRenderer(SimpleExhaustRenderer* r) { m_exhaust = r; }

    // ── 硬件访问 ──
    ShipHardware&       hardware()       { return m_hardware; }
    const ShipHardware& hardware() const { return m_hardware; }

    // ── AI 导航参数 (供 EnemyCmd 使用) ──
    EnemyNavParams enemyNavParams;

private:
    TelemetrySnapshot::Feedback executeGun(const ShipCommand::FireGun& fg, float dt,
                                            std::vector<Bullet>& bullets, int& bulletId);

    // ── 火控 ──
    FireControl m_fireControl;    // ★ 每个敌人一个火控

    // ── 角运动参数 ──
    float m_maxAngVel   = 180.f;   // °/s
    float m_maxAngAccel = 240.f;   // °/s²

    // ── 外观 ──
    ParticleSystem* m_particles = nullptr;
    SimpleExhaustRenderer* m_exhaust = nullptr;

    // ── 初始推进剂 (用于 snapshot) ──
    float m_initialPropellant_kg = 100.f;

    // ── 推进参数 (从引擎模块读, ApplyRocketThrust 消费) ──
    float m_maxThrust_N         = 0.f;   // 最大推力 (N)
    float m_exhaustVelocity_mps = 0.f;   // 排气速度 (m/s)
    float m_propellantMass_kg   = 0.f;   // 运行时剩余推进剂 (kg)

    // ── 硬件（装配器输出）──
    ShipHardware m_hardware;
};
