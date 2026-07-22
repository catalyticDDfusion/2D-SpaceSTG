#include "ShipEnemy.h"
#include "ShipPlayer.h"
#include "Bullet.h"
#include "Missile.h"
#include "../world/Nagv.h"
#include "../world/effects.h"
#include "../world/SimpleExhaustRenderer.h"
#include <cmath>
#include <cstdlib>

// ============================================================
// 构造
// ============================================================

ShipEnemy::ShipEnemy(const ShipConfig& cfg, sf::Vector2f pos, sf::Vector2f vel)
    : Rocket(pos, vel, cfg.dryMass_kg, Rocket::Config{
          .maxThrust_N         = cfg.engine.maxThrust_N,
          .exhaustVelocity_mps = cfg.engine.exhaustVelocity_mps,
          .propellantMass_kg   = cfg.engine.propellantMass_kg
      })
    , enemyGun(cfg.guns.empty() ? 0.5f : cfg.guns[0].cooldown_s, 0.f, 1,
                cfg.guns.empty() ? std::vector<AmmoSlot>{} : cfg.guns[0].slots)
    , m_missileLauncher(cfg.missiles.empty() ? 10.0f : cfg.missiles[0].cooldown_s, 1)
    , ciws(cfg.hasCIWS ? cfg.ciwsAmmo : AmmoType{},
           cfg.hasCIWS ? cfg.ciwsAmmoCapacity : 0,
           cfg.ciwsCooldown_s, 1, cfg.ciwsClosingTime_s, 25.f)
    , m_initialPropellant_kg(cfg.engine.propellantMass_kg)
    , m_fireControl(1)   // ownerType = 1 (enemy side)
{
    // ── 导弹弹药库 ──
    if (!cfg.missiles.empty() && cfg.missiles[0].ammo) {
        m_missileMag.init(*cfg.missiles[0].ammo, cfg.missiles[0].capacity);
        m_missileLauncher.setMagazine(&m_missileMag);
    }

    // ── 装甲 ──
    if (!cfg.armorLayers.empty()) {
        for (size_t li = 0; li < cfg.armorLayers.size(); ++li) {
            const auto& layer = cfg.armorLayers[li];
            armor.AddLayer(layer.name, layer.scheme, layer.thickness_m);
            if (!layer.hullSections.empty())
                armor.BuildHull(static_cast<int>(li), layer.hullSections);
        }
        if (!cfg.modules.empty())
            armor.BuildModules(cfg.modules);
    }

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

    // ── 能力 ──
    m_capabilities = cfg.toCapabilities();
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
        float rad = angle * 3.14159265f / 180.f;
        sf::Vector2f facingDir(std::cos(rad), std::sin(rad));
        Rocket::thrust(dt, cmd.thrustRequest, facingDir);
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

    // ── CIWS（目标由 FireControl 分配）──
    {
        auto orders = m_fireControl.evaluate(dt, missiles, position, velocity,
                                              m_missileMag.getCount());
        ciws.update(dt, position, velocity, orders.ciwsTarget, bullets, bulletId);

        // ★ 动能拦截器：自动发射
        for (auto* tgt : orders.kineticTargets) {
            if (!tgt || tgt->isDead()) continue;
            LaunchCommand lc;
            lc.target          = tgt;
            lc.guidance        = GuidanceMode::ImprovedPN;
            lc.navGain         = 5.f;
            lc.fuze            = FuzeMode::Contact;
            lc.proxDist        = 50.f;
            lc.contactStandoff = 5.f;
            m_missileLauncher.tryLaunch(dt, position, velocity, tgt, lc, missiles);
        }
        m_fireControl.reportKineticLaunched(
            static_cast<int>(orders.kineticTargets.size()));
    }

    // ── 主炮 ──
    if (cmd.fireGun.active) {
        auto fb = executeGun(cmd.fireGun, dt, bullets, bulletId);
        results.push_back(fb);
    }

    // ── 导弹 ──
    if (cmd.launchMissile.active) {
        auto fb = executeMissile(cmd.launchMissile, dt, missiles, player);
        if (!fb.result.empty()) results.push_back(fb);
    }

    return results;
}

TelemetrySnapshot::Feedback ShipEnemy::executeGun(const ShipCommand::FireGun& fg, float dt,
                                                    std::vector<Bullet>& bullets, int& bulletId) {
    float bulletSpeed = enemyGun.getBulletSpeed();
    (void)fg;  // aimPoint 暂未使用，保留预判逻辑

    // 使用 Nagv 做预判瞄准 (复用旧逻辑)
    // 需要玩家数据，由外部通过 Bullet speed 参数传入
    // 这里简化为: 如果有 aimPoint 就用它，否则跳过
    if (fg.active) {
        // 临时: 直接朝 aimPoint 射击
        sf::Vector2f aimDir = fg.aimPoint - position;
        float len = std::sqrt(aimDir.x * aimDir.x + aimDir.y * aimDir.y);
        if (len > 0.001f) {
            aimDir /= len;
            enemyGun.tryFire(dt, position, velocity, aimDir, bullets, bulletId);
            return {"GUN", "FIRED"};
        }
    }
    return {"GUN", ""};
}

TelemetrySnapshot::Feedback ShipEnemy::executeMissile(const ShipCommand::LaunchMissile& lm, float dt,
                                                        std::list<Missile>& missiles,
                                                        const ShipPlayer* player) {
    if (!player || player->isDead()) {
        return {"MISSILE", "NO_TARGET"};
    }

    // 需要 const_cast 因为 MissileLauncher 期望非 const Body*
    LaunchCommand lc;
    lc.target          = const_cast<ShipPlayer*>(player);  // target 在内部被设为 nullptr
    (void)lm;  // 使用默认弹种参数

    if (m_missileLauncher.tryLaunch(dt, position, velocity,
                                     const_cast<ShipPlayer*>(player), lc, missiles)) {
        return {"MISSILE", "LAUNCHED"};
    }
    return {"MISSILE", "COOLDOWN"};
}

// ============================================================
// 物理更新
// ============================================================

void ShipEnemy::updatePhysics(float dt) {
    Rocket::update(dt);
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

    snap.propellant_kg    = fuelMass;   // Rocket 的推进剂
    snap.maxPropellant_kg = m_initialPropellant_kg;

    snap.position = position;
    snap.velocity = velocity;
    snap.speed_mps = std::sqrt(velocity.x * velocity.x + velocity.y * velocity.y);

    snap.bulletCount = enemyGun.getAmmoCount();
    snap.missileCount = m_missileMag.getCount();

    return snap;
}

// ============================================================
// 渲染
// ============================================================

void ShipEnemy::draw(sf::RenderWindow& window) {
    armor.Draw(window);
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
