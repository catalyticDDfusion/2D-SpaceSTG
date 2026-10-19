#pragma once
#include "ShipEntity.h"
#include "../system/propulsion/PropulsionSystem.h"
#include <SFML/Graphics.hpp>
#include <vector>
#include <list>

class Bullet;
class Missile;
class ShipEnemy;
class BloomRenderer;

// ============================================================
// ShipPlayer — 玩家飞船 (执行层)
// ============================================================
// 职责: 接收 ShipCommand → 验证 → 执行 → 产出 TelemetrySnapshot。
// 共享状态/渲染/运动学推进/查询在 ShipEntity；本类只留【玩家差异核】：
//   推进+反应堆(PropulsionSystem)、控制态、乘员血量/乘员舱死亡、ASM/核弹、
//   加力音、反应堆几何喂 exhaust。控制核不模板化（见 ShipEntity 注释）。
// 不读键盘/鼠标，不读 UI。所有输入通过 ShipCommand 进入。
// ============================================================

class ShipPlayer : public ShipEntity {
public:
    ShipPlayer(const ShipConfig& cfg, sf::Vector2f pos, sf::Vector2f vel);

    // ── 核心接口 ──
    // ★ executeCommand 只设状态（推力/旋转/反应堆/核弹请求）；位姿推进在帧末的
    //   ShipEntity::updateKinematics（每 tick 一次，玩家/敌舰同帧序）。
    //   fireWeapons 已统一到 ShipEntity（炮管预转/主炮/CIWS/导弹发射共用同一帧序）。
    std::vector<TelemetrySnapshot::Feedback>
        executeCommand(const ShipCommand& cmd, float dt) override;
    TelemetrySnapshot snapshot() const override;

    void prepareStep(float dt) override;


    bool  isDead() const override;

    int m_thrustHandle = -1;

    void setBloom(BloomRenderer* b) { m_propulsion.setBloom(b); }

    PropulsionSystem m_propulsion;

    float cmdAfterburner() const { return m_cmdAfterburner; }

    bool consumeDetonateNuke();         // 返回并清除请求

    // ── 姿态：刹车角距（小地图圆缘"预测停止位置"的数据源）──
    /// 以当前角速度全力反转，还会【多转】多少度才停住（恒 ≥ 0，单位 deg）。
    /// ★ α 一律【实测】：每 kAngAccelSampleSec 记一个 |Δω|/Δt（区间头尾角速度差），
    ///   1 s 滑窗取最大值。不去算 τ/I（那要碰 protected 的硬件数据），也不用名义上限。
    /// ★ 窗内没有有效样本（稳态自转：Δω≡0，测不到 α）或结果非有限 → 返回哨兵 -1（不可用）；
    ///   只有"角速度≈0"才返回 0。渲染侧把 <0 与 >两周一律当【过大】处理。
    /// ★ 每帧由 snapshot() 读进 TelemetrySnapshot::brakeDist_deg。
    float brakeDistDeg() const;

private:
    void executeThrust();                          // 仅副作用：把已设好的油门/加力目标喂给引擎
    TelemetrySnapshot::Feedback executeRotation(const ShipCommand& cmd, float dt);
    TelemetrySnapshot::Feedback executeReactor(const ShipCommand::ReactorCmd& rc);

    float m_cmdThrottle    = 1.0f;
    float m_cmdAfterburner = 0.f;   // 引擎回写衰减值，PlayingState 经 cmdAfterburner() 读
    bool  m_thrustActive = false;
    bool  m_shiftHeld    = false;

    float m_crewHP    = 100.f;
    float m_maxCrewHP = 100.f;

    bool m_detonateNukeRequest = false;

    static constexpr int   kAngAccelSamples   = 10;     // 样本数（1 s / 0.1 s）
    static constexpr float kAngAccelSampleSec = 0.1f;   // 采样间隔 (s)
    static constexpr float kAngAccelMin_dps2  = 1.f;    // 低于此值视为无有效样本 → 不预测
    float m_angAccel[kAngAccelSamples] = {};            // 环形：每样本一个 |α| (deg/s²)
    int   m_angAccelIdx   = 0;                          // 下一个写入位置
    float m_angAccelTimer = 0.f;                        // 距下个采样点的累计时间 (s)
    float m_angVelSample  = 0.f;                        // 上次采样点时刻的 ω (deg/s)
};
