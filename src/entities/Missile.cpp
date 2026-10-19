#include "Missile.h"
#include "core/Constants.h"   // Const::PI
#include "../world/effects.h"
#include "../world/SimpleExhaustRenderer.h"
#include "../world/ShipRenderer.h"
#include "../system/weapon/warhead/Warhead.h"   // detonateWarhead / DetonationContext
#include <cmath>

#include "../world/Nagv.h"

// 稳定唯一 ID 计数器
unsigned long long Missile::s_nextId = 1;

Missile::Missile(sf::Vector2f pos, sf::Vector2f vel, int ownerType,
                 Body* target,
                 const MissileAmmoType& ammo, const LaunchCommand& cmd)
    : Rocket(pos, vel,
             ammo.dryMass_kg + (ammo.warhead() ? ammo.warhead()->mass_kg : 0.f),
             Rocket::Config{
               .maxThrust_N         = ammo.thrust_N,
               .exhaustVelocity_mps = ammo.exhaustVelocity_mps,
               .propellantMass_kg   = ammo.propellantMass_kg
             })
    , ownerType(ownerType)
    , m_warhead(ammo.warhead())   // ★ 弹种引用表项名，发射时解析成表指针（表和进程同寿）
    , m_target(target)
    , m_mission(cmd.mission)
    , m_fuze(ammo.fuze)
    , m_proxFuseDist(ammo.proxDist)
    , m_contactStandoff(kMissileContactStandoff)
    , m_aimPoint(cmd.aimPoint)
    , m_aimSource(cmd.aimSource)
    , m_batchId(cmd.batchId)
    , m_bodyLength(ammo.bodyLength)
    , m_bodyWidth(ammo.bodyWidth)
    , m_id(s_nextId++)
{
    shape.setRadius(1.0f);
    shape.setOrigin(sf::Vector2f(1.f, 1.f));
    shape.setFillColor(ammo.color);
    shape.setPosition(position);

    m_navGain = 0.95f * ammo.navGain + 0.05f * (static_cast<float>(rand()) / static_cast<float>(RAND_MAX));

    float hl = ammo.bodyLength * 0.5f;  // 半长
    float hw = ammo.bodyWidth  * 0.5f;  // 半宽
    m_armor.AddLayer(ammo.bodyScheme, ammo.bodyThickness);
    m_armor.AddHullPlate(0, { 0.f, -hl }, {-hw, hl});   // 左刃
    m_armor.AddHullPlate(0, {-hw, hl}, { hw, hl});       // 后底
    m_armor.AddHullPlate(0, { hw, hl}, { 0.f, -hl});     // 右刃
    m_armor.SetPosition(position);
    m_armor.SetVelocity(velocity);
}

void Missile::update(float deltaTime) {
    if (m_destroyed) return;
    sf::Vector2f targetPos(0.f, 0.f);
    sf::Vector2f targetVel(0.f, 0.f);
    bool hasTarget = false;

    if (m_target && !m_target->isDead()) {
        targetPos = m_target->getPosition();
        targetVel = m_target->getVelocity();
        hasTarget = true;
    }

    if (getPropellantMass() > 0.f) {
        sf::Vector2f thrustDir(0.f, 0.f);

        if (hasTarget) {
            thrustDir = missileAi(position, velocity, targetPos, targetVel, m_navGain);
        } else {
            // ★ 驾束制导：每帧从动态源读取当前鼠标位置
            if (m_aimSource)
                m_aimPoint = *m_aimSource;
            if (m_aimPoint.x != 0.f || m_aimPoint.y != 0.f)
                thrustDir = mouseChase(position, m_aimPoint);
        }

        float dirLen2 = thrustDir.x * thrustDir.x + thrustDir.y * thrustDir.y;
        if (dirLen2 > 0.0001f) {
            auto result = thrust(deltaTime, 1.0f, thrustDir);
            // ★ 指向 = 制导方向：鼻尖沿轴向（=推力方向），导航参数决定鼻尖朝哪
            angle = std::atan2(thrustDir.y, thrustDir.x) * 180.f / Const::PI;

            if (result.active && m_exhaust) {
                sf::Vector2f dir = thrustDir / std::sqrt(dirLen2);
                SimpleExhaustState es;
                es.nozzlePos    = position - dir * 1.5f;
                es.direction    = -dir;
                es.length       = 3.f + 8.f * (result.thrustForce_N / getMaxThrust());
                es.halfAngleDeg = 45.f;               // 斜边与轴向 45°
                es.opacity      = 0.8f;
                es.color        = sf::Color::White;   // 白色（统一颜色）
                es.active       = true;
                m_exhaust->submit(es);
            }
        }
    }

    if (getPropellantMass() <= 0.f) {
        selfDestructTimer += deltaTime;
    }

    if (m_targetDied) {
        m_noTargetTimer += deltaTime;
        if (m_noTargetTimer > 3.f)
            m_destroyed = true;  // 目标死后 3s 自毁（不放粒子）
    }

    if (hasTarget && isInterceptor()) {
        sf::Vector2f toTarget = targetPos - position;
        sf::Vector2f relVel   = velocity - targetVel;
        float dot = toTarget.x * relVel.x + toTarget.y * relVel.y;
        if (dot < 5.f) {  // 不再接近目标 → 废了
            m_wastedTimer += deltaTime;
            if (m_wastedTimer > 3.f)
                m_destroyed = true;  // 飞越目标，直接消失（不放粒子）
        } else {
            m_wastedTimer = 0.f;
        }
    }

}

void Missile::updateKinematics(float deltaTime) {
    Rocket::commitStep(deltaTime);
    shape.setPosition(position);
    m_armor.SetPosition(position);
    m_armor.SetVelocity(velocity);
    m_armor.SetRotation(angle+90.f);
}

void Missile::draw(sf::RenderWindow& window) const {
    if (ShipRenderer::isWireframe()) m_armor.Draw(window);
    else ShipRenderer::draw(window, m_armor);
}

void Missile::destroy() {
    m_destroyed = true;
    if (m_particles) {
        float totalMass = getTotalMass();
        int count = static_cast<int>(std::sqrt(totalMass) * 2.f);
        if (count < 5)  count = 5;
        if (count > 200) count = 200;
        float speed = std::sqrt(velocity.x * velocity.x + velocity.y * velocity.y);
        m_particles->emit(
            position, velocity,
            sf::Vector2f(0.f, -1.f),
            360.f,
            speed * 0.3f, 50.f,
            count,
            0.8f, 0.3f,
            isInterceptor() ? sf::Color(100, 200, 255) : sf::Color(255, 200, 80)
        );
    }
}

bool Missile::resolveProximityFuse(const std::vector<ArmorSystem*>& allTargets,
                                  IProjectileSink* projectiles, float dt) {
    if (m_fuze != FuzeMode::Proximity) return false;
    if (!m_target || m_target->isDead()) return false;
    ArmorSystem* tgtArmor = m_target->getArmorSystem();
    if (!tgtArmor) return false;

    sf::Vector2f tc = m_target->getPosition();
    sf::FloatRect tb = m_target->getBounds();
    float targetSize = (tb.size.x > tb.size.y) ? tb.size.x : tb.size.y;
    float triggerR = targetSize + m_proxFuseDist;

    // 外推“本 tick 末运动学更新将要执行的那一步”的落点 = position + v·dt
    //（与弹道扫掠窗口同一口径，不用“上一帧实际位移”外推）
    const sf::Vector2f nextPos = position + velocity * dt;
    float nd2 = (nextPos.x - tc.x) * (nextPos.x - tc.x)
              + (nextPos.y - tc.y) * (nextPos.y - tc.y);
    if (nd2 < triggerR * triggerR) {
        detonate(allTargets, projectiles);
        return true;
    }
    return false;
}

void Missile::detonate(const std::vector<ArmorSystem*>& armorTargets,
                       IProjectileSink* projectiles) {
    // 就近引爆：爆心 = 当前位置，弹柱朝向 = 速度方向
    sf::Vector2f dir = velocity;
    const float len2 = dir.x * dir.x + dir.y * dir.y;
    dir = (len2 > 0.0001f) ? dir / std::sqrt(len2) : sf::Vector2f(1.f, 0.f);
    detonate(position, dir, armorTargets, projectiles);
}

void Missile::detonate(sf::Vector2f hitPoint, sf::Vector2f flightDir,
                       const std::vector<ArmorSystem*>& armorTargets,
                       IProjectileSink* projectiles) {
    m_destroyed = true;

    DetonationContext ctx{
        hitPoint, velocity, flightDir, ownerType,
        m_bodyWidth, getTotalMass(),
        armorTargets, projectiles
    };
    if (m_warhead) detonateWarhead(*m_warhead, ctx);

    // 弹体碎解粒子：核弹由闪屏取代，其余都放。
    // ★ 本函数唯一的 kind 判断 —— 待战斗部有粒子出口后移入其视听。
    if (!m_warhead || m_warhead->kind != WarheadDef::Kind::Nuclear)
        destroy();
}

bool Missile::isDead() const {
    if (m_destroyed) return true;
    if (getPropellantMass() <= 0.f && selfDestructTimer >= 5.0f) return true;
    // 任意一片甲片破甲超过脆弱阈值(5%, 与储罐同源) → 命中即失效。
    // 导弹很脆弱：局部击穿即引爆（脆弱阈值 5%）。
    for (const auto& plate : m_armor.GetPlates()) {
        if (plate.DestroyedRatio() > FragileBreachThreshold()) return true;
    }
    return false;
}

sf::FloatRect Missile::getBounds() const { return m_armor.GetAABB(); }

sf::FloatRect Missile::GetSweptAABB(float dt) const {
    // 半宽 = max(2×弹长, |vx*dt|)，即使导弹旋转也能兜住
    float halfExtent = m_bodyLength * 2.f;
    float halfW = std::max(halfExtent, std::abs(velocity.x * dt));
    float halfH = std::max(halfExtent, std::abs(velocity.y * dt));

    sf::Vector2f end = position + velocity * dt;
    float x0 = std::min(position.x, end.x) - halfW;
    float y0 = std::min(position.y, end.y) - halfH;
    float x1 = std::max(position.x, end.x) + halfW;
    float y1 = std::max(position.y, end.y) + halfH;
    return sf::FloatRect({x0, y0}, {x1 - x0, y1 - y0});
}

