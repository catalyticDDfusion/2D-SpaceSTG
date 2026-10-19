#pragma once
#include "ShipEntity.h"
#include "../world/Nagv.h"            // ShipAiState
#include <SFML/Graphics.hpp>
#include <vector>

// ============================================================
// ShipEnemy — 敌舰 (执行层)
// ============================================================
// 职责: 接收 ShipCommand → 验证 → 执行 → 产出 TelemetrySnapshot。
// AI 决策在 EnemyCmd 完成。共享状态/渲染/运动学推进/查询在 ShipEntity；
// 本类只留【敌舰差异核】：化学推力(储罐抽 H2O)、bang-bang 转向 + 主发矢量反解、
// shipAiState、结构死亡判定。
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

    void prepareStep(float dt) override;


    bool  isDead() const override;

    ShipAiState shipAiState;

    bool canManeuver() const;

private:
    // ── 控制核（敌舰专用）──
    // 化学推进: 从储罐抽 H2O, 按火箭方程施加推力（沿喷管轴, 含矢量偏转）。
    // ★ 返回本帧实际推力(N)：旋转分支的喷管反解需要它（T=0 → 喷管零权限，回退轮）。
    float applyThrustFromFluid(float dt, float throttle);

    void submitExhaust();

    bool  m_thrustActive = false;  // 本帧真的抽到工质并施力 (储罐抽空 → 熄火；透明度写死不受油门影响)

    float m_maxThrust_N         = 0.f;   // 最大推力 (N)
    float m_exhaustVelocity_mps = 0.f;   // 排气速度 (m/s)
};
