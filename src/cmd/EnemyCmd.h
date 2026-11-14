#pragma once
#include "ShipCommand.h"
#include "ShipCapabilities.h"
#include "../contract/TelemetrySnapshot.h"
#include "../world/Nagv.h"          // Station / ShipAiState / NavTuning
#include <SFML/System/Vector2.hpp>

// ============================================================
// EnemyCmd — AI 指令层
// ============================================================

class EnemyCmd {
public:
    EnemyCmd();

    void bindCapabilities(const ShipCapabilities& caps);
    const ShipCapabilities& caps() const { return m_defaultCaps; }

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
    void buildMissileCmd(ShipCommand& cmd, sf::Vector2f selfPos, sf::Vector2f selfVel,
                         sf::Vector2f playerPos, sf::Vector2f playerVel,
                         float dt, ShipAiState& aiState, bool weaponsFree);

    ShipCapabilities m_defaultCaps;

    NavTuning m_tuning;

    int   m_asmBatchSize = 6;      // 单轮投送量 (发)
    float m_asmBatchCd   = 3.0f;    // 投送冷却 (s)
    // 发射门控（两层）：
    //   ① 战术距离：与目标距离 > m_launchRange_m → 不释放（贴到内圈才齐射）
    //   ② Δv 极限锁：以导弹 Δv 解拦截无解 / 超动力段 → 无论多近都不打（追不上）
    float m_launchRange_m = 10000.f;
    float m_asmFlightTimeFactor = 1.5f;   // 拦截耗时 > 动力段×此系数 → 够不着

    float m_throttleRate  = 0.5f;    // 节流速率 (1/s)
};
