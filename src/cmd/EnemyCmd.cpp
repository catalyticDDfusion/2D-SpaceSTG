#include "EnemyCmd.h"
#include "../world/Nagv.h"
#include "../core/Constants.h"   // Const::PI
#include <cmath>
#include <algorithm>

// ============================================================
// 构造
// ============================================================

// 绝对速度上限：防止远距离接近把速度推到极高（Δv 巨大 → 烧光工质 → 回不来）。
// 制动距离限速 √(2·a·d) 还会随推力变大而放宽，故必须有这个"硬上限"。
EnemyCmd::EnemyCmd() {
    m_tuning.vMax = 600.f;   // m/s；可调
}

// ============================================================
// bindCapabilities
// ============================================================

void EnemyCmd::bindCapabilities(const ShipCapabilities& caps) {
    m_defaultCaps = caps;
}

// ============================================================
// build
// ============================================================

ShipCommand EnemyCmd::build(const TelemetrySnapshot& self,
                            const Station& station,
                            sf::Vector2f playerPos, sf::Vector2f playerVel,
                            float dt,
                            ShipAiState& aiState) {
    ShipCommand cmd;

    buildMovementCmd(cmd, self, station, playerPos, dt, aiState);
    buildGunCmd(cmd, self, playerPos, playerVel);
    buildMissileCmd(cmd, self.position, self.velocity, playerPos, playerVel,
                    dt, aiState, station.weaponsFree);

    return cmd;
}

// ============================================================
// 移动：跟踪阵位 + 姿态仲裁（对敌 vs 机动）
// ============================================================

void EnemyCmd::buildMovementCmd(ShipCommand& cmd, const TelemetrySnapshot& self,
                                const Station& station, sf::Vector2f playerPos,
                                float dt, ShipAiState& aiState) {
    // ── 1. 期望加速度：PD 追阵位（按本舰满油门加速度限幅）──
    // ★ station.coast（滑行/迎弹段）：不推进——aDes 归零，仅保持船头对敌。
    //   用于同航战"威胁距离内"与飞掠"危险区"：彻底停止速度修正，
    //   杜绝"屁股对敌还在加速"（那是各舰相对舰队均值做修正造成的）。
    sf::Vector2f aDes = station.coast
        ? sf::Vector2f(0.f, 0.f)
        : guidanceAccel(self.position, self.velocity, station,
                        self.maxAccel_mps2, m_tuning);

    // ── 1a. 前向锥约束（平行战）：把 aDes 夹到 coneDir 周围 ±cone 半角内。
    //   反向（along<=0）→ 归零（不反向推）；横向超限 → 按锥边界缩回（不横船）。
    if (station.forwardCone && !station.coast) {
        const float along = aDes.x * station.coneDir.x + aDes.y * station.coneDir.y;
        if (along <= 0.f) {
            aDes = sf::Vector2f(0.f, 0.f);
        } else {
            const sf::Vector2f perp = aDes - station.coneDir * along;
            const float perpLen = std::sqrt(perp.x * perp.x + perp.y * perp.y);
            const float cosH = std::clamp(m_tuning.coneCos, 1e-3f, 1.f);
            const float sinH = std::sqrt(std::max(0.f, 1.f - cosH * cosH));
            const float maxPerp = along * (sinH / cosH);
            if (perpLen > maxPerp && perpLen > 1e-6f)
                aDes = station.coneDir * along + perp * (maxPerp / perpLen);
        }
    }

    // ── 1b. 机动迟滞：防止 aDes 在死区边界反复横跳导致船头来回摆（"苍蝇"）──
    // 进入：> aDead；退出：< 0.4·aDead（滞回）。
    if (station.coast) {
        aiState.maneuvering = false;
    } else {
        const float aLen = std::sqrt(aDes.x * aDes.x + aDes.y * aDes.y);
        if (!aiState.maneuvering) { if (aLen > m_tuning.aDead) aiState.maneuvering = true; }
        else                       { if (aLen < m_tuning.aDead * 0.4f) aiState.maneuvering = false; }
    }
    const sf::Vector2f aForAtt = aiState.maneuvering ? aDes : sf::Vector2f(0.f, 0.f);

    // ── 2. 姿态仲裁：对敌（指向玩家）优先，机动用喷管解耦 ──
    // ★ gimbal 开关关闭时传 0 → 仲裁退化为"机动时船头=推力方向、否则对敌"，
    //   且不产生任何喷管偏转（避免反扭矩自转）。见 m_gimbalEnabled。
    const float gimbalLimit = m_gimbalEnabled ? self.gimbalLimit_deg : 0.f;
    sf::Vector2f aimDir = playerPos - self.position;
    AttitudeOutput att = arbitrateAttitude(aimDir, aForAtt, gimbalLimit, m_tuning);

    cmd.aimDirection  = self.position + att.noseDir;   // 船头目标（世界点）
    cmd.gimbalRequest = att.gimbal;

    // 调试方向（供可视化）：对敌瞄准方向 / 目标速度(推力)方向
    {
        float al = std::sqrt(aimDir.x * aimDir.x + aimDir.y * aimDir.y);
        aiState.dbgAimDir = (al > 1e-6f) ? sf::Vector2f(aimDir / al) : sf::Vector2f(1.f, 0.f);
        float tl = std::sqrt(aForAtt.x * aForAtt.x + aForAtt.y * aForAtt.y);
        aiState.dbgThrustDir = (tl > 1e-6f) ? sf::Vector2f(aForAtt / tl) : aiState.dbgAimDir;
    }

    // ── 3. 节流：对准了才推进，量 = 需求/满油门 ──
    float rawThrottle = 0.f;
    float aLen = std::sqrt(aDes.x * aDes.x + aDes.y * aDes.y);
    if (self.maxAccel_mps2 > 1e-6f && aLen >= m_tuning.aDead) {
        float noseDeg = std::atan2(att.noseDir.y, att.noseDir.x) * 180.f / Const::PI;
        float err = std::fabs(wrapPiDeg(noseDeg - self.angle));
        if (err < m_tuning.noseTolDeg)
            rawThrottle = std::clamp(aLen / self.maxAccel_mps2, 0.f, 1.f);
    }

    // ── 4. 节流速率限幅（状态存于每舰 aiState，防多舰串扰）──
    float maxDelta = m_throttleRate * dt;
    float delta    = rawThrottle - aiState.currentThrottle;
    if (delta >  maxDelta) delta =  maxDelta;
    if (delta < -maxDelta) delta = -maxDelta;
    aiState.currentThrottle += delta;

    cmd.thrustRequest  = m_defaultCaps.canThrust ? 1.f : 0.f;
    cmd.throttleTarget = aiState.currentThrottle;
}

// ============================================================
// 主炮
// ============================================================

void EnemyCmd::buildGunCmd(ShipCommand& cmd, const TelemetrySnapshot& self,
                           sf::Vector2f playerPos, sf::Vector2f playerVel) {
    if (!m_defaultCaps.canFireGun) return;

    // 目标追踪模态(mode1): 把"原始目标(坐标+速度)"交给执行层, 由各炮用本炮口+本炮弹速现算提前量。
    (void)self;
    cmd.gun.fireControl = true;
    cmd.gun.mode        = 1;
    cmd.gun.aimPos      = playerPos;
    cmd.gun.targetVel   = playerVel;
    cmd.gun.fire        = true;
}

// ============================================================
// 对舰导弹投送
// ============================================================

void EnemyCmd::buildMissileCmd(ShipCommand& cmd, sf::Vector2f selfPos, sf::Vector2f selfVel,
                               sf::Vector2f playerPos, sf::Vector2f playerVel,
                               float dt, ShipAiState& aiState, bool weaponsFree) {
    if (!m_defaultCaps.canLaunchMissile) return;
    if (!weaponsFree) return;   // 意图阶段未到（如突击前段/脱离段）→ 不发射

    // ── 发射门控（两层）──
    // ① 战术距离：贴到 m_launchRange_m 内才释放（距离外不计时并清零）
    const sf::Vector2f d = playerPos - selfPos;
    if (d.x * d.x + d.y * d.y > m_launchRange_m * m_launchRange_m) {
        aiState.asmBatchTimer = 0.f;
        return;
    }
    // ② Δv 极限锁：以导弹自身 Δv 估"追不追得上"；追不上则无论多近都不打。
    const float dv = m_defaultCaps.missileDeltaV_mps;
    const float tb = m_defaultCaps.missileBurnTime_s;
    if (dv <= 0.f) { aiState.asmBatchTimer = 0.f; return; }

    const sf::Vector2f hit = predictiveInterceptVector(selfPos, selfVel, playerPos, playerVel, dv);
    if (hit.x == 0.f && hit.y == 0.f) { aiState.asmBatchTimer = 0.f; return; }
    const float hitLen = std::sqrt(hit.x * hit.x + hit.y * hit.y);
    if (tb > 0.f && hitLen / dv > tb * m_asmFlightTimeFactor) { aiState.asmBatchTimer = 0.f; return; }

    aiState.asmBatchTimer += dt;
    if (aiState.asmBatchTimer < m_asmBatchCd) return;

    aiState.asmBatchTimer = 0.f;
    cmd.launchASM.active = true;
    cmd.launchASM.count  = m_asmBatchSize;
}
