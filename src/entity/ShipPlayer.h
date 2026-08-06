#pragma once
#include "Body.h"
#include "../system/propulsion/PropulsionSystem.h"
#include "../system/weapon/Ciws.h"
#include "../system/weapon/Gun.h"
#include "../system/fluid/FluidSystem.h"
#include "../system/armor/ArmorSystem.h"
#include "../system/weapon/MissileMagazine.h"
#include "../system/weapon/MissileLauncher.h"
#include "../world/FireControl.h"
#include "../cmd/ShipCommand.h"
#include "../cmd/ShipCapabilities.h"
#include "../ui/core/TelemetrySnapshot.h"
#include "../shipyard/ShipConfig.h"
#include <SFML/Graphics.hpp>
#include <vector>
#include <list>

class Bullet;
class Missile;
class ShipEnemy;
class ParticleSystem;

// ============================================================
// ShipPlayer — 玩家飞船 (执行层)
// ============================================================
// 职责: 接收 ShipCommand → 验证 → 执行 → 产出 TelemetrySnapshot。
// 不读键盘/鼠标，不读 UI。所有输入通过 ShipCommand 进入。
// ============================================================

class ShipPlayer : public Body {
public:
    ShipPlayer(const ShipConfig& cfg, sf::Vector2f pos, sf::Vector2f vel);

    // ── 核心新接口 ──
    std::vector<TelemetrySnapshot::Feedback>
        executeCommand(const ShipCommand& cmd, float dt,
                       std::vector<Bullet>& bullets,
                       std::list<Missile>& missiles,
                       std::list<ShipEnemy>& enemies,
                       int& bulletId);
    TelemetrySnapshot snapshot() const;
    ShipCapabilities  getCapabilities() const { return m_capabilities; }

    // ── 物理更新 ──
    void updatePhysics(float dt);

    // ── 渲染 (不变) ──
    void draw(sf::RenderWindow& window);
    void drawExhaustSplashes(sf::RenderWindow& window,
                             const std::list<ShipEnemy>& enemies) const;

    // ── 尾焰伤害 ──
    void applyExhaustDamage(std::list<ShipEnemy>& enemies,
                            std::list<Missile>& missiles, float deltaTime);

    // ── 查询 ──
    sf::Vector2f getMuzzlePosition() const { return position; }
    bool  isDead() const override;
    sf::FloatRect getBounds() const override { return armor.GetAABB(); }
    ArmorSystem* getArmorSystem() override { return &armor; }
    const ArmorSystem* getArmorSystem() const override { return &armor; }
    float getBulletSpeed() const;
    void  ResetFuel()          { m_fluid.reloadAll(); }

    // ── 推进器音效句柄 ──
    int m_thrustHandle = -1;

    // ── 光晕 ──
    void setBloom(BloomRenderer* b) { m_propulsion.setBloom(b); }
    const ExhaustState& getExhaustState() const { return m_pendingExhaust; }
    ExhaustState& getExhaustStateRef() { return m_pendingExhaust; }

    // ── 粒子 ──
    void setParticles(ParticleSystem* ps) { m_particles = ps; }

    // ── 子系统公开 ──
    PropulsionSystem m_propulsion;
    Gun          mainGun;
    ArmorSystem  armor;
    FluidSystem  m_fluid;
    FireControl& fireControl() { return m_fireControl; }  // ★ 供 PlayingState 访问

    // ── 控制状态公开 (供 PlayingState 同步限幅) ──
    float m_cmdAfterburner = 0.f;       // 加力目标 k (引擎可能衰减)

    // ── 核弹引爆请求（空格 → PlayingState 执行引爆）──
    bool consumeDetonateNuke();         // 返回并清除请求

private:
    // ── 内部执行方法 ──
    TelemetrySnapshot::Feedback executeThrust(const ShipCommand& cmd, float dt);
    TelemetrySnapshot::Feedback executeRotation(const ShipCommand& cmd, float dt);
    TelemetrySnapshot::Feedback executeGun(const ShipCommand::FireGun& fg, float dt,
                                            std::vector<Bullet>& bullets, int& bulletId);
    TelemetrySnapshot::Feedback executeReactor(const ShipCommand::ReactorCmd& rc);

    // 辅助：向存活的发射器均分发射任务
    int launchFromLauncher(int idx, float dt, Body* target, GuidanceMode guidance, FuzeMode fuze,
                           float proxDist, float contactStandoff, bool isInterceptor, int count,
                           std::list<Missile>& missiles);

    void syncVisuals();
    void buildArmorFromConfig(const ShipConfig& cfg);

    // ── 弹药（每个 MissileDef 对应一个独立弹匣 + 发射器）──
    std::vector<MissileMagazine>  m_missileMags;
    std::vector<MissileLauncher>  m_launchers;

    // ── CIWS ──
    Ciws m_ciws;

    // ── 火控 ──
    FireControl m_fireControl;    // ★ 每个舰船一个火控实例

    // ── 控制状态 (硬件侧，直接使用命令值，无 ramp) ──
    float m_cmdThrottle  = 1.0f;
    bool  m_thrustActive = false;
    bool  m_shiftHeld    = false;

    // ── 角运动参数 (从 ShipConfig 读取) ──
    float m_maxAngVel   = 240.f;   // °/s
    float m_maxAngAccel = 360.f;   // °/s²

    // ── 乘员 ──
    float m_crewHP    = 100.f;
    float m_maxCrewHP = 100.f;

    // ── 核弹引爆请求（空格边沿置位，PlayingState 消费）──
    bool m_detonateNukeRequest = false;

    // ── 渲染 ──
    ExhaustState m_pendingExhaust;
    ParticleSystem* m_particles = nullptr;

    // ── 能力 ──
    ShipCapabilities m_capabilities;
    ShipConfig       m_config;
};
