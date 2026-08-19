#include "ShipEnemy.h"
#include "ShipPlayer.h"
#include "Bullet.h"
#include "Missile.h"
#include "../entities/Rocket.h"       // ApplyRocketThrust 共享推进例程
#include "../world/Nagv.h"
#include "../world/effects.h"
#include "../world/SimpleExhaustRenderer.h"
#include "../world/ShipRenderer.h"
#include <cmath>
#include <cstdlib>

namespace {

// ── EngineDef → 推进参数（敌舰不从 Rocket 继承，自行存参数并调共享例程）──
Rocket::Config rocketConfigFromConfig(const ShipConfig& cfg) {
    Rocket::Config c;
    if (const EngineDef* e = ShipHardware::FindEngine(cfg)) {
        c.maxThrust_N         = e->maxThrust_N;
        c.exhaustVelocity_mps = e->exhaustVelocity_mps;
        c.propellantMass_kg   = e->propellantMass_kg;
    }
    return c;
}

}  // namespace

// ============================================================
// 构造
// ============================================================

ShipEnemy::ShipEnemy(const ShipConfig& cfg, sf::Vector2f pos, sf::Vector2f vel)
    : Body(pos, vel, ShipDryMassKg(cfg),
           rocketConfigFromConfig(cfg).propellantMass_kg, 0.f)
    , m_initialPropellant_kg(rocketConfigFromConfig(cfg).propellantMass_kg)
    , m_fireControl(1, cfg.combat)   // ownerType = 1 (enemy side)
{
    // ── 推进参数：从引擎模块读 Chemical 三参数（推进剂初值已注入 Body::fuelMass）──
    const Rocket::Config rc = rocketConfigFromConfig(cfg);
    m_maxThrust_N         = rc.maxThrust_N;
    m_exhaustVelocity_mps = rc.exhaustVelocity_mps;
    m_propellantMass_kg   = rc.propellantMass_kg;

    // ── 装配硬件：装甲几何 + 子系统模块 + 能力 + 交战规则 ──
    ShipHardware::Build(m_hardware, armor, cfg, 1);

    // ── 角运动 ──
    setAngularMode(AngularMode::Simulated);
    m_maxAngVel   = cfg.maxAngularVel_dps;
    m_maxAngAccel = cfg.angularAccel_dps2;
    float L = (cfg.colliderH > cfg.colliderW) ? cfg.colliderH : cfg.colliderW;
    setShapeFactor(L * L / 12.f);

    // ── AI 导航参数 ──
    enemyNavParams.optimalDistance  = 750.f + rand() % 200;
    enemyNavParams.radialFactor     = 0.05f;
    enemyNavParams.tangentialFactor = 3.0f;
    enemyNavParams.orbitDirection   = (rand() % 2 == 0) ? 1.0f : -1.0f;
    enemyNavParams.linearDamping    = 0.005f;
}

// ============================================================
// executeCommand
// ============================================================

std::vector<TelemetrySnapshot::Feedback>
ShipEnemy::executeCommand(const ShipCommand& cmd, float dt,
                           std::vector<Bullet>& bullets,
                           std::list<Missile>& missiles,
                           int& bulletId,
                           const ShipPlayer* player) {
    std::vector<TelemetrySnapshot::Feedback> results;

    // ── 推进：主引擎沿船头指向喷射，推力方向 = 船体朝向 ──
    if (cmd.thrustRequest > 0.f) {
        // ★ 引擎模块被摧毁 → 停止推进（ApplyRocketThrust 无此门控，此处拦截）
        bool engineAlive = !m_hardware.hasEngine
                         || !armor.IsModuleDestroyed(m_hardware.engineModuleId);
        if (engineAlive) {
            float rad = angle * 3.14159265f / 180.f;
            sf::Vector2f facingDir(std::cos(rad), std::sin(rad));
            ApplyRocketThrust(*this, dt, cmd.thrustRequest, facingDir,
                              m_propellantMass_kg,
                              m_maxThrust_N, m_exhaustVelocity_mps);
        }
    }

    // ── 旋转：bang-bang 控制器，每帧根据 (误差, 当前角速度) 决定加速/减速 ──
    if (cmd.aimDirection.x != 0.f || cmd.aimDirection.y != 0.f) {
        sf::Vector2f toTarget = cmd.aimDirection - position;
        float len2 = toTarget.x * toTarget.x + toTarget.y * toTarget.y;
        if (len2 > 0.0001f) {
            float desiredAngle = std::atan2(toTarget.y, toTarget.x) * 180.f / 3.14159265f;
            float error = desiredAngle - angle;
            while (error > 180.f)  error -= 360.f;
            while (error < -180.f) error += 360.f;

            // 以当前角速度刹车所需距离 (deg)
            float stopDist = (angularVelocity * angularVelocity) / (2.f * m_maxAngAccel);

            float alpha;
            if (std::abs(error) < 0.5f && std::abs(angularVelocity) < 1.f) {
                alpha = 0.f;  // 到达目标，停住
            } else if (error > 0.f) {
                // 目标在逆时针方向
                if (angularVelocity < -1.f) {
                    alpha =  m_maxAngAccel;   // 正往反方向转 → 刹车（逆时针加力）
                } else if (error <= stopDist) {
                    alpha = -m_maxAngAccel;   // 快到了 → 减速
                } else {
                    alpha =  m_maxAngAccel;   // 加速接近
                }
            } else {
                // 目标在顺时针方向
                if (angularVelocity > 1.f) {
                    alpha = -m_maxAngAccel;   // 正往反方向转 → 刹车
                } else if (-error <= stopDist) {
                    alpha =  m_maxAngAccel;   // 快到了 → 减速
                } else {
                    alpha = -m_maxAngAccel;   // 加速接近
                }
            }

            float I = getMomentOfInertia();
            applyTorque(alpha * I);
        }
    }

    // ── CIWS + 动能拦截（目标由 FireControl 分配 → 拦截队列，发射管自取）──
    {
        auto orders = m_fireControl.evaluate(dt, missiles, position, velocity,
                                             m_hardware);
        for (auto& ciws : m_hardware.ciws) {
            if (!ciws.isAlive()) continue;   // 炮台模块被摧毁 → 跳过
            ciws.update(dt, position, velocity, orders.ciwsTarget, bullets, bulletId);
        }
    }

    // ── 发射管自取双队列（拦截优先；所有管互为备份）──
    m_hardware.updateLaunchers(dt, position, velocity, missiles);

    // ── 主炮 ──
    if (cmd.fireGun.active) {
        auto fb = executeGun(cmd.fireGun, dt, bullets, bulletId);
        results.push_back(fb);
    }

    // ── 导弹 (测试期间禁用) ──
    //     重新启用时：请求入 m_hardware.asmQueue，由存活发射管自取（与玩家同路径）
    // if (cmd.launchMissile.active) {
    //     ... enqueue ASM request ...
    // }

    return results;
}

TelemetrySnapshot::Feedback ShipEnemy::executeGun(const ShipCommand::FireGun& fg, float dt,
                                                    std::vector<Bullet>& bullets, int& bulletId) {
    (void)fg;  // aimPoint 暂未使用，保留预判逻辑

    bool fired = false;
    if (fg.active) {
        // 临时: 直接朝 aimPoint 射击
        sf::Vector2f aimDir = fg.aimPoint - position;
        float len = std::sqrt(aimDir.x * aimDir.x + aimDir.y * aimDir.y);
        if (len > 0.001f) {
            aimDir /= len;
            for (auto& g : m_hardware.guns) {
                // Gun::tryFire 内部检查 isAlive()（含模块摧毁）
                if (g.tryFire(dt, position, velocity, aimDir, bullets, bulletId))
                    fired = true;
            }
        }
    }
    return fired ? TelemetrySnapshot::Feedback{"GUN", "FIRED"}
                 : TelemetrySnapshot::Feedback{"GUN", ""};
}

// ============================================================
// 物理更新
// ============================================================

void ShipEnemy::updatePhysics(float dt) {
    Body::update(dt);
    if (angularVelocity >  m_maxAngVel) angularVelocity =  m_maxAngVel;
    if (angularVelocity < -m_maxAngVel) angularVelocity = -m_maxAngVel;
    armor.SetPosition(position);
    armor.SetVelocity(velocity);
    armor.SetRotation(angle+90.f);
}

// ============================================================
// snapshot
// ============================================================

TelemetrySnapshot ShipEnemy::snapshot() const {
    TelemetrySnapshot snap;

    snap.propellant_kg    = fuelMass;   // 当前推进剂 (Body::fuelMass, ApplyRocketThrust 维护)
    snap.maxPropellant_kg = m_initialPropellant_kg;

    snap.position = position;
    snap.velocity = velocity;
    snap.speed_mps = std::sqrt(velocity.x * velocity.x + velocity.y * velocity.y);

    const Gun* gun = m_hardware.primaryGun();
    snap.bulletCount = gun ? gun->getAmmoCount() : 0;
    int totalMissiles = 0;
    for (const auto& slot : m_hardware.magazines) totalMissiles += slot.mag.totalCount();
    snap.missileCount = totalMissiles;

    return snap;
}

// ============================================================
// 渲染
// ============================================================

void ShipEnemy::draw(sf::RenderWindow& window) {
    if (ShipRenderer::isWireframe()) armor.Draw(window);
    else ShipRenderer::draw(window, armor);
}

// ============================================================
// 死亡判定
// ============================================================

bool ShipEnemy::isDead() const {
    bool anyAttackAlive = false;
    for (int i = 0; i < armor.GetModuleCount(); ++i) {
        if (armor.IsModuleDestroyed(i)) continue;
        const auto* def = armor.GetModuleDef(i);
        if (def && def->type == ModuleType::Attack) {
            anyAttackAlive = true;
            break;
        }
    }
    return !anyAttackAlive;
}

float ShipEnemy::getBulletSpeed() const {
    const Gun* gun = m_hardware.primaryGun();
    return gun ? gun->getBulletSpeed() : 1000.f;
}
