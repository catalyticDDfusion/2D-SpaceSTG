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
    void buildMissileCmd(ShipCommand& cmd, sf::Vector2f selfPos, sf::Vector2f selfVel,
                         sf::Vector2f playerPos, sf::Vector2f playerVel,
                         float dt, ShipAiState& aiState, bool weaponsFree);

    ShipCapabilities m_defaultCaps;

    // ── 导航调参（常数集中处）──
    NavTuning m_tuning;

    // ── 敌方喷管矢量开关 ──
    // ★ 暂关：喷管反扭矩 ≈ T·L·sinγ 远大于敌舰动量轮上限，轮压不住 → 自转失控。
    //   在"用喷管做主转向执行器"或"提高轮扭矩"之前，先禁用（仲裁自动退化为
    //   "机动时船头=推力方向"）。置 true 即启用。
    bool m_gimbalEnabled = false;

    // ── ASM 投送节奏（冷却计时器在每舰 ShipAiState.asmBatchTimer）──
    int   m_asmBatchSize = 6;      // 单轮投送量 (发)
    float m_asmBatchCd   = 3.0f;    // 投送冷却 (s)
    // 发射门控（两层）：
    //   ① 战术距离：与目标距离 > m_launchRange_m → 不释放（贴到内圈才齐射）
    //   ② Δv 极限锁：以导弹 Δv 解拦截无解 / 超动力段 → 无论多近都不打（追不上）
    float m_launchRange_m = 10000.f;
    float m_asmFlightTimeFactor = 1.5f;   // 拦截耗时 > 动力段×此系数 → 够不着

    // ── 节流速率限幅 ──
    float m_throttleRate  = 0.5f;    // 节流速率 (1/s)
};
