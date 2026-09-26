#pragma once
#include "ShipCommand.h"
#include "ShipCapabilities.h"
#include "../contract/TelemetrySnapshot.h"
#include "../world/Nagv.h"          // Station / ShipAiState / NavTuning
#include <SFML/System/Vector2.hpp>

// ============================================================
// EnemyCmd — AI 指令层
// ============================================================
// 职责: 读战场状态 + 本舰阵位(Station) + 飞船能力, 产出 ShipCommand。
// 单舰层导航：跟踪舰队层给的阵位（guidanceAccel + arbitrateAttitude）。
// 同一套代码适配所有船型 —— AI 风格由能力自动推导。
// ============================================================

class EnemyCmd {
public:
    EnemyCmd();

    // 换船/初始化时调用
    void bindCapabilities(const ShipCapabilities& caps);
    const ShipCapabilities& caps() const { return m_defaultCaps; }

    // 每帧主接口: 自身遥测 + 本舰阵位 + 战场状态 → ShipCommand
    //   station   : 舰队层解算的阵位；不属于舰队时上层传"原地保持"阵位
    //   aiState   : 每舰持久状态（跨帧节流/计时；防多舰串扰）
    ShipCommand build(const TelemetrySnapshot& self,
                      const Station& station,
                      sf::Vector2f playerPos, sf::Vector2f playerVel,
                      float dt,
                      ShipAiState& aiState);

private:
    void buildMovementCmd(ShipCommand& cmd, const TelemetrySnapshot& self,
                          const Station& station, sf::Vector2f playerPos,
                          float dt, ShipAiState& aiState);
    void buildGunCmd(ShipCommand& cmd, const TelemetrySnapshot& self,
                     sf::Vector2f playerPos, sf::Vector2f playerVel);
    void buildMissileCmd(ShipCommand& cmd, float dt, ShipAiState& aiState);

    ShipCapabilities m_defaultCaps;

    // ── 导航调参（常数集中处）──
    NavTuning m_tuning;

    // ── ASM 投送节奏（冷却计时器在每舰 ShipAiState.asmBatchTimer）──
    int   m_asmBatchSize = 6;      // 单轮投送量 (发)
    float m_asmBatchCd   = 3.0f;    // 投送冷却 (s)

    // ── 节流速率限幅 ──
    float m_throttleRate  = 0.5f;    // 节流速率 (1/s)
};
