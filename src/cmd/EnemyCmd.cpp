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
                              float bulletSpeed_mps, float dt,
                              EnemyNavParams& navParams) {
    ShipCommand cmd;

    buildMovementCmd(cmd, self, playerPos, playerVel, dt, navParams);
    buildGunCmd(cmd, self, playerPos, playerVel, bulletSpeed_mps);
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
    cmd.thrustDirection = navParams.lastThrustDir;

    // ── 2. 大小：urgency → 连续节流 ──
    float urgencyPos = std::clamp(nav.positionError / m_R_saturate, 0.f, 1.f);
    float urgencyVel = std::clamp(nav.velocityError / m_V_saturate, 0.f, 1.f);
    float urgency    = std::max({urgencyPos, urgencyVel, m_combatUrgency});

    float rawThrottle = m_minThrottle + urgency * (1.f - m_minThrottle);

    // ── 3. 节流速率限幅（状态存于每舰 navParams，防多敌舰串扰）──
    float maxDelta = m_throttleRate * dt;
    float delta    = rawThrottle - navParams.currentThrottle;
    if (delta >  maxDelta) delta =  maxDelta;
    if (delta < -maxDelta) delta = -maxDelta;
    navParams.currentThrottle += delta;

    cmd.thrustRequest = m_defaultCaps.canThrust ? navParams.currentThrottle : 0.f;

    // ── 4. 船头指向机动方向 ──
    cmd.aimDirection = self.position + cmd.thrustDirection;
}

// ============================================================
// 主炮
// ============================================================

void EnemyCmd::buildGunCmd(ShipCommand& cmd, const TelemetrySnapshot& self,
                            sf::Vector2f playerPos, sf::Vector2f playerVel,
                            float bulletSpeed_mps) {
    if (!m_defaultCaps.canFireGun) return;

    // 预判瞄准 (复用 Nagv): 瞄准真实预测命中点, 而非固定距离点。
    // 这样 executeGun 里 aimDir = aimPoint - 炮台原点 才指向真实目标,
    // 避免"固定 100m 假想点 + 炮台偏 35m"导致的系统性偏差。
    sf::Vector2f aimPoint = predictiveInterceptPoint(
        self.position, self.velocity,
        playerPos, playerVel, bulletSpeed_mps);

    if (aimPoint.x != 0.f || aimPoint.y != 0.f) {
        cmd.fireGun.active = true;
        cmd.fireGun.aimPoint = aimPoint;
    }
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
