#pragma once
#include "Body.h"
#include "../system/propulsion/PropulsionSystem.h"
#include "../system/fluid/FluidSystem.h"
#include "../system/armor/ArmorSystem.h"
#include "../world/FireControl.h"
#include "../cmd/ShipCommand.h"
#include "../ui/core/TelemetrySnapshot.h"
#include "../shipyard/ShipConfig.h"
#include "../shipyard/ShipHardware.h"
#include "../shipyard/ShipMassModel.h"
#include <SFML/Graphics.hpp>
#include <vector>
#include <list>

class Bullet;
class Missile;
class ShipEnemy;
class ParticleSystem;
class BloomRenderer;

// ============================================================
// ShipPlayer — 玩家飞船 (执行层)
// ============================================================
// 职责: 接收 ShipCommand → 验证 → 执行 → 产出 TelemetrySnapshot。
// 不读键盘/鼠标，不读 UI。所有输入通过 ShipCommand 进入。
// 子系统模块由 ShipHardware 装配器从 ShipConfig 生成，
// 本类只持有硬件 + 驱动物理。
// ============================================================

class ShipPlayer : public Body {
public:
    ShipPlayer(const ShipConfig& cfg, sf::Vector2f pos, sf::Vector2f vel);

    // ── 核心新接口 ──
    // ★ executeCommand 只设状态（推力/旋转/反应堆/核弹请求），物理积分在 updatePhysics；
    //   fireWeapons 在积分【后】调用，用最新炮口位置开火（消除"子弹出生点落后船体"的一帧滞后）。
    std::vector<TelemetrySnapshot::Feedback>
        executeCommand(const ShipCommand& cmd, float dt);
    std::vector<TelemetrySnapshot::Feedback>
        fireWeapons(const ShipCommand& cmd, float dt,
                    std::vector<Bullet>& bullets,
                    std::list<Missile>& missiles,
                    int& bulletId);
    TelemetrySnapshot snapshot() const;
    ShipCapabilities  getCapabilities() const { return m_hardware.installedCaps; }

    // ── 物理更新 ──
    void updatePhysics(float dt);

    // ── 渲染 ──
    void draw(sf::RenderWindow& window);             // 只画船体（不透明填充+甲带）
    void drawExhaust(sf::RenderWindow& window);      // 尾焰单独画（PlayingState 在特效层调用，置于船体之上）
    void drawExhaustSplashes(sf::RenderWindow& window,
                             const std::list<ShipEnemy>& enemies) const;

    // ── 尾焰伤害 ──
    void applyExhaustDamage(std::list<ShipEnemy>& enemies,
                            std::list<Missile>& missiles, float deltaTime);

    // ── 查询 ──
    sf::Vector2f getMuzzlePosition() const { return hullOrigin(); }
    int getCollisionType() const override { return 1; }   // ★ 玩家阵营 (船-船撞击)
    bool  isDead() const override;
    sf::FloatRect getBounds() const override { return armor.GetAABB(); }
    ArmorSystem* getArmorSystem() override { return &armor; }
    const ArmorSystem* getArmorSystem() const override { return &armor; }
    float getBulletSpeed() const;
    void  ResetFuel()          { m_fluid.reloadAll(); }

    // ── 推进器音效句柄 ──
    int m_thrustHandle = -1;

    // ── 光晕 / 粒子 ──
    void setBloom(BloomRenderer* b) { m_propulsion.setBloom(b); }
    const ExhaustState& getExhaustState() const { return m_pendingExhaust; }
    ExhaustState& getExhaustStateRef() { return m_pendingExhaust; }
    void setParticles(ParticleSystem* ps) { m_particles = ps; }

    // ── 子系统公开 ──
    PropulsionSystem m_propulsion;
    ArmorSystem  armor;
    FluidSystem  m_fluid;
    FireControl& fireControl() { return m_fireControl; }  // ★ 供 PlayingState 访问

    // ── 控制状态公开 (供 PlayingState 同步限幅) ──
    float m_cmdAfterburner = 0.f;

    // ── 硬件访问 ──
    ShipHardware&       hardware()       { return m_hardware; }
    const ShipHardware& hardware() const { return m_hardware; }

    // ── 核弹引爆请求（空格 → PlayingState 执行引爆）──
    bool consumeDetonateNuke();         // 返回并清除请求

private:
    // ── 内部执行方法 ──
    TelemetrySnapshot::Feedback executeThrust(const ShipCommand& cmd, float dt);
    TelemetrySnapshot::Feedback executeRotation(const ShipCommand& cmd, float dt);
    void updateGunBarrels(float dt, sf::Vector2f aimPoint);   // 每帧常跑: 炮管预转 (跟随鼠标)
    TelemetrySnapshot::Feedback executeGun(const ShipCommand::FireGun& fg, float dt,
                                            std::vector<Bullet>& bullets, int& bulletId);
    TelemetrySnapshot::Feedback executeReactor(const ShipCommand::ReactorCmd& rc);

    void syncVisuals();

    // 喷管尾缘世界锚点 (原点 + 外法向); 有 Nozzle 模块 → true, 否则 false (调用方回退)
    bool computeNozzleAnchor(sf::Vector2f& outPos, sf::Vector2f& outDir) const;

    // ── 硬件（装配器输出：武器/储罐/引擎/能力/交战规则）──
    ShipHardware  m_hardware;

    // ── 火控 ──
    FireControl   m_fireControl;

    // ── 控制状态 (硬件侧，直接使用命令值，无 ramp) ──
    float m_cmdThrottle  = 1.0f;
    bool  m_thrustActive = false;
    bool  m_shiftHeld    = false;

    // ── 角运动参数 (从 ShipConfig 读取) ──
    float m_maxAngVel   = 240.f;
    float m_maxAngAccel = 360.f;
    float m_wheelTorque = 0.f;      // 魔法动量轮扭矩上限 (N·m)

    // ── 质量模型（质心 + 转动惯量唯一来源）──
    ShipMassModel m_mass;

    // ── 乘员 ──
    float m_crewHP    = 100.f;
    float m_maxCrewHP = 100.f;

    // ── 核弹引爆请求（空格边沿置位，PlayingState 消费）──
    bool m_detonateNukeRequest = false;

    // ── 渲染 ──
    ExhaustState m_pendingExhaust;
    ParticleSystem* m_particles = nullptr;
};
