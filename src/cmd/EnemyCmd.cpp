#include "EnemyCmd.h"
#include "../world/Nagv.h"
#include <cmath>
#include <algorithm>

// ============================================================
// 构造
// ============================================================

EnemyCmd::EnemyCmd() = default;

// ============================================================
// bindCapabilities — 从能力自动推导 AI 风格
// ============================================================

void EnemyCmd::bindCapabilities(const ShipCapabilities& caps) {
    m_defaultCaps = caps;

    // ── 接战距离 ──
    if (caps.canLaunchMissile && caps.radarRange_m > 5000.f) {
        m_engageDist = caps.radarRange_m * 0.8f;   // 远程导弹船
    } else if (caps.canLaunchMissile) {
        m_engageDist = 3000.f;                      // 短程导弹船
    } else if (caps.canFireGun) {
        m_engageDist = 800.f;                       // 纯炮船
    } else {
        m_engageDist = 0.f;                         // 无武装 → 不接战
    }

    // ── 脱离距离 ──
    if (!caps.hasArmor) {
        m_disengageDist = 2000.f;                   // 无装甲 → 远离
    } else if (caps.maxTurnRate_dps > 300.f) {
        m_disengageDist = 500.f;                    // 高机动 → 近身缠斗
    } else {
        m_disengageDist = 1000.f;
    }

    // ── 风筝打法 ──
    m_preferKiting = (caps.maxAccel_gees > 10.f)       // 高机动
                  || (!caps.hasArmor)                  // 无装甲
                  || (caps.canLaunchMissile && caps.missileSlots >= 2); // 多导弹
}

// ============================================================
// build
// ============================================================

ShipCommand EnemyCmd::build(const TelemetrySnapshot& self,
                              sf::Vector2f playerPos, sf::Vector2f playerVel,
                              float dt,
                              EnemyNavParams& navParams) {
    ShipCommand cmd;

    buildMovementCmd(cmd, self, playerPos, playerVel, dt, navParams);
    buildGunCmd(cmd, self, playerPos, playerVel);
    buildMissileCmd(cmd, self, playerPos);

    return cmd;
}

// ============================================================
// 移动
// ============================================================

void EnemyCmd::buildMovementCmd(ShipCommand& cmd, const TelemetrySnapshot& self,
                                 sf::Vector2f playerPos, sf::Vector2f playerVel,
                                 float dt, EnemyNavParams& navParams) {
    // ── 1. 方向：Nagv 矢量场 ──
    NagvOutput nav = enemyAI(playerPos, playerVel,
                              self.position, self.velocity, navParams);

    if (nav.direction.x != 0.f || nav.direction.y != 0.f)
        navParams.lastThrustDir = nav.direction;

    // ── 2. 大小：urgency → 节流，线性映射到 [kThrottleMin, kThrottleMax] 窗 ──
    // 化学敌舰默认整窗 0..1（旧 m_minThrottle=0.1 怠速是聚变"维持临界"误套，已去掉）。
    // 未来如需非 0..1 窗（如 0.5..1.1 设巡航下限/超节流上限），改由舰船配置/编辑器提供。
    float urgencyPos = std::clamp(nav.positionError / m_R_saturate, 0.f, 1.f);
    float urgencyVel = std::clamp(nav.velocityError / m_V_saturate, 0.f, 1.f);
    float urgency    = std::max({urgencyPos, urgencyVel, m_combatUrgency});

    constexpr float kThrottleMin = 0.f;   // 节流窗下界
    constexpr float kThrottleMax = 1.f;   // 节流窗上界
    float rawThrottle = (kThrottleMax - kThrottleMin) * urgency + kThrottleMin;

    // ── 3. 节流速率限幅（状态存于每舰 navParams，防多敌舰串扰）──
    float maxDelta = m_throttleRate * dt;
    float delta    = rawThrottle - navParams.currentThrottle;
    if (delta >  maxDelta) delta =  maxDelta;
    if (delta < -maxDelta) delta = -maxDelta;
    navParams.currentThrottle += delta;

    // clean model: 推进开关(0/1)与节流目标分字段承载；节流 0..1 走 throttleTarget，
    // 与玩家共用结构（玩家同字段但量纲 0.25..4 功率比）。
    cmd.thrustRequest  = m_defaultCaps.canThrust ? 1.f : 0.f;
    cmd.throttleTarget = navParams.currentThrottle;

    // ── 4. 船头指向机动方向 ──
    cmd.aimDirection = self.position + navParams.lastThrustDir;
}

// ============================================================
// 主炮
// ============================================================

void EnemyCmd::buildGunCmd(ShipCommand& cmd, const TelemetrySnapshot& self,
                            sf::Vector2f playerPos, sf::Vector2f playerVel) {
    if (!m_defaultCaps.canFireGun) return;

    // 目标追踪模态(mode1): 把"原始目标(坐标+速度)"交给执行层, 由各炮用本炮口+本炮弹速现算提前量。
    // 提前量随炮口偏移/弹速而异 → 多主炮各自正确, 不再在 cmd 层以船心算一次(只对中心那门对)。
    // fire 恒 true = 进火控即打; 射程/拦截无解的门控由执行层扛(无解 → 本帧不动炮、不射)。
    cmd.gun.fireControl = true;
    cmd.gun.mode        = 1;
    cmd.gun.aimPos      = playerPos;
    cmd.gun.targetVel   = playerVel;
    cmd.gun.fire        = true;
}

// ============================================================
// 导弹
// ============================================================

void EnemyCmd::buildMissileCmd(ShipCommand& cmd, const TelemetrySnapshot& self,
                                sf::Vector2f playerPos) {
    if (!m_defaultCaps.canLaunchMissile) return;

    float dist = std::sqrt(
        (playerPos.x - self.position.x) * (playerPos.x - self.position.x) +
        (playerPos.y - self.position.y) * (playerPos.y - self.position.y));

    // 仅在接战距离内且冷却完毕时发射
    // 发射计时由 ShipEnemy 管理，这里只表达"我想发射"
    if (dist < m_engageDist && dist > 100.f) {
        cmd.launchMissile.active = true;
    }
}
