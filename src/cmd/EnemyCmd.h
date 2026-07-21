#pragma once
#include "ShipCommand.h"
#include "ShipCapabilities.h"
#include "../ui/core/TelemetrySnapshot.h"
#include "../world/Nagv.h"          // EnemyNavParams, NagvOutput
#include <SFML/System/Vector2.hpp>

// ============================================================
// EnemyCmd — AI 指令层
// ============================================================
// 职责: 读战场状态 + 飞船能力, 产出 ShipCommand。
// 同一套代码适配所有船型——AI 风格由能力自动推导。
// ============================================================

class EnemyCmd {
public:
    EnemyCmd();

    // 换船/初始化时调用
    void bindCapabilities(const ShipCapabilities& caps);
    const ShipCapabilities& caps() const { return m_defaultCaps; }

    // 每帧主接口: 根据自身遥测 + 战场状态 产出 ShipCommand
    // dt 用于节流速率限幅，navParams 用于导航矢量场
    ShipCommand build(const TelemetrySnapshot& self,
                       sf::Vector2f playerPos, sf::Vector2f playerVel,
                       float bulletSpeed_mps, float dt,
                       const EnemyNavParams& navParams);

private:
    void buildMovementCmd(ShipCommand& cmd, const TelemetrySnapshot& self,
                          sf::Vector2f playerPos, sf::Vector2f playerVel,
                          float dt, const EnemyNavParams& navParams);
    void buildGunCmd(ShipCommand& cmd, const TelemetrySnapshot& self,
                     sf::Vector2f playerPos, sf::Vector2f playerVel,
                     float bulletSpeed_mps);
    void buildMissileCmd(ShipCommand& cmd, const TelemetrySnapshot& self,
                          sf::Vector2f playerPos);

    ShipCapabilities m_defaultCaps;

    // AI 风格参数（从能力推导）
    float m_engageDist    = 800.f;
    float m_disengageDist = 0.f;
    bool  m_preferKiting  = false;

    // ── 节流状态（跨帧连续）──
    sf::Vector2f m_lastThrustDir{1.f, 0.f};  // 推力方向维持
    float        m_currentThrottle = 0.05f;   // 当前节流（限幅用）

    // ── urgency / 节流参数 ──
    float m_minThrottle   = 0.1f;   // 怠速节流（聚变堆维持临界）
    float m_throttleRate  = 0.5f;    // 节流速率 (1/s), 2秒 0→1
    float m_R_saturate    = 2000.f;  // 距离满急标度 (m)
    float m_V_saturate    = 500.f;   // 相对速度满急标度 (m/s)
    float m_combatUrgency = 0.f;     // 战斗紧迫度 [0,1]，暂恒为0

    // 发射计时
    float m_missileTimer = 0.f;

    // 前一帧 C 状态（边沿触发）
    bool m_launchFlag = false;
};
