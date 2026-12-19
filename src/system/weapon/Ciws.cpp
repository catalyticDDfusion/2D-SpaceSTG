#include "Ciws.h"
#include "../../entities/Missile.h"
#include "../../entities/Bullet.h"
#include "core/Constants.h"   // Const::PI
#include "core/Nagv.h"        // perpPropUnitVector (比例导引) / predictiveInterceptVector
#include "core/audio/CiwsSound.h"
#include <cmath>
#include <algorithm>

namespace {
// CIWS 定时引信提前量 (s)：装订时间 = 预计命中时间 − 本值（用户定）。
constexpr float kCiwsFuseLead_s = 0.2f;
// CIWS 开火门限：炮口指向与预判拦截点的夹角误差不超过 2° 才允许开火。
constexpr float kCiwsFireAlignDeg = 2.f;
}  // namespace

Ciws::Ciws(const AmmoType& ammo, int capacity, float cooldown,
           int owner, float closingTime)
    : gun(cooldown, owner)
    , ownerType(owner)
    , minClosingTime(closingTime)
{
    gun.addAmmoSlot(ammo, capacity);
}

void Ciws::update(float deltaTime, sf::Vector2f hostPos, sf::Vector2f hostVel,
                  float shipWorldAngleRad, Missile* target,
                  std::vector<Bullet>& bullets, int& bulletId) {
    if (!target || target->isDead()) return;
    if (!isAlive()) return;

    if (m_module.bound()) hostPos = m_module.center();

    float bulletSpeed = gun.getBulletSpeed();

    sf::Vector2f relPos = target->getPosition() - hostPos;
    sf::Vector2f relVel = target->getVelocity() - hostVel;

    if (relPos.x * relVel.x + relPos.y * relVel.y >= 0) return;

    float dist = std::sqrt(relPos.x * relPos.x + relPos.y * relPos.y);
    if (dist < 0.001f) return;

    float closingTime = dist / std::sqrt(relVel.x * relVel.x + relVel.y * relVel.y);
    if (closingTime >= minClosingTime) return;

    // —— 预判瞄准（精确拦截点方向；CIWS 门控只影响何时开火，不影响命中率）——
    sf::Vector2f aimDir = perpPropUnitVector(
        hostPos, hostVel,
        target->getPosition(), target->getVelocity(),
        bulletSpeed);

    if (aimDir.x == 0.f && aimDir.y == 0.f) return;

    // —— 炮塔步进（射界随船头转 → 各向异性）；门控通过才开火 ——
    float targetAng = std::atan2(aimDir.y, aimDir.x);
    if (!gun.trackTurret(deltaTime, shipWorldAngleRad, targetAng,
                         kCiwsFireAlignDeg * Const::PI / 180.f))
        return;

    // —— 开火：沿炮口实际世界指向（跟踪已使炮口对准拦截点）——
    sf::Vector2f fireDir = gun.barrelWorldDir(shipWorldAngleRad);

    // —— 定时引信装订时间（只对带战斗部的 CIWS 弹种有意义；其余弹种是死值）——
    float fuseT = 0.f;
    if (const AmmoType* at = gun.getAmmoTypePtr(); at && at->warhead()) {
        const sf::Vector2f iv = predictiveInterceptVector(
            hostPos, hostVel,
            target->getPosition(), target->getVelocity(),
            bulletSpeed);
        const float L = std::sqrt(iv.x * iv.x + iv.y * iv.y);
        if (L > 0.f) fuseT = std::max(0.f, L / bulletSpeed - kCiwsFuseLead_s);
    }

    if (gun.tryFire(deltaTime, hostPos, hostVel, fireDir, bullets, bulletId, fuseT)) {
        if (ownerType == 0) {
            CiwsSound::playRound();
        }
    }
}
