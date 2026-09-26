#pragma once
#include "ShipEntity.h"
#include "../world/Nagv.h"            // ShipAiState
#include <SFML/Graphics.hpp>
#include <vector>
#include <list>

class Bullet;
class Missile;
class SimpleExhaustRenderer;

// ============================================================
// ShipEnemy — 敌舰 (执行层)
// ============================================================
// 职责: 接收 ShipCommand → 验证 → 执行 → 产出 TelemetrySnapshot。
// AI 决策在 EnemyCmd 完成。共享状态/渲染/运动学推进/查询在 ShipEntity；
// 本类只留【敌舰差异核】：化学推力(储罐抽 H2O)、bang-bang 转向、
// trackTurret 单程对敌、shipAiState、结构死亡判定。
// ★ 推进: 不继承 Rocket（那是"本身就是火箭"的实体用的），
//   直接挂 Body，化学/核热推力从储罐抽取反应质量(H2O)施加，
//   质量流率 = 油门×maxThrust/Ve，公式与 Rocket 无漂移。
// ============================================================

class ShipEnemy : public ShipEntity {
public:
    ShipEnemy(const ShipConfig& cfg, sf::Vector2f pos, sf::Vector2f vel);

    // ── 核心接口 ──
    // ★ executeCommand 只设状态（推进/旋转）；位姿推进在帧末的 ShipEntity::updateKinematics。
    //   fireWeapons 已统一到 ShipEntity（共用玩家同一帧序, 差异只是 cfg 门控容差更严/音效静默）。
    std::vector<TelemetrySnapshot::Feedback>
        executeCommand(const ShipCommand& cmd, float dt) override;
    TelemetrySnapshot snapshot() const override;

    // ── 物理阶段准备：熄火判定 + 尾焰几何喂出 ──
    void prepareStep(float dt) override;

    // ── 渲染 ──
    // 船体 draw 在 ShipEntity。

    // ── 查询 ──
    // getCollisionType 在 ShipEntity(返回 m_ownerType: 0玩家/1敌/-1残骸)
    bool  isDead() const override;

    // ── 粒子 / 尾焰 ──
    void setExhaustRenderer(SimpleExhaustRenderer* r) { m_exhaust = r; }

    // ── AI 导航持久状态 (供 EnemyCmd 使用；跨帧节流/计时) ──
    ShipAiState shipAiState;

    // ── 舰队层查询：满油门线加速度 / 是否可机动（引擎完好且有余料）──
    float maxAccel() const {
        const float m = getTotalMass();
        return (m > 0.f) ? (m_maxThrust_N / m) : 0.f;
    }
    bool canManeuver() const;

private:
    // ── 控制核（敌舰专用）──
    // 化学推进: 从储罐抽 H2O 反应质量, 按火箭方程施加推力（方向随喷管矢量偏转）
    void applyThrustFromFluid(float dt, float throttle);

    // ── 尾焰（物理阶段末提交；锚点与本帧渲染的船体同基准 —— 位姿在 tick 末才推进）──
    void submitExhaust();

    // ── 外观 ──
    SimpleExhaustRenderer* m_exhaust = nullptr;

    // ── 尾焰状态（每帧由 executeCommand / applyThrustFromFluid 刷新）──
    bool  m_thrustActive = false;  // 本帧真的抽到工质并施力 (储罐抽空 → 熄火；透明度写死不受油门影响)

    // ── 推进参数 (从引擎模块读) ──
    float m_maxThrust_N         = 0.f;   // 最大推力 (N)
    float m_exhaustVelocity_mps = 0.f;   // 排气速度 (m/s)
};
