#include "Ciws.h"
#include "../../entities/Missile.h"
#include "../../entities/Bullet.h"
#include "../../world/Nagv.h"        // perpPropUnitVector (比例导引)
#include "../../world/music.h"
#include <cmath>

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
    // —— 由 FireControl 指定目标，不再内部扫描 ——
    if (!target || target->isDead()) return;
    if (!isAlive()) return;   // 绑定模块后含模块摧毁检查

    // 绑定模块后从炮台挂架位置射击 (不再是船中心)
    if (m_module.bound()) hostPos = m_module.center();

    float bulletSpeed = gun.getBulletSpeed();

    sf::Vector2f relPos = target->getPosition() - hostPos;
    sf::Vector2f relVel = target->getVelocity() - hostVel;

    // 点乘: 正值=远离, 负值=靠近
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
    // 开火沿炮管实际世界指向（与主炮一致）；炮管在跟踪精确拦截点, 门控宽只是早开火,
    // 命中率由旋转速度决定（能及时对准拦截点）。
    float targetAng = std::atan2(aimDir.y, aimDir.x);
    if (!gun.trackTurret(deltaTime, shipWorldAngleRad, targetAng)) return;  // ±15° 门控

    // —— 开火：沿炮口实际世界指向（跟踪已使炮口对准拦截点）——
    sf::Vector2f fireDir = gun.barrelWorldDir(shipWorldAngleRad);
    if (gun.tryFire(deltaTime, hostPos, hostVel, fireDir, bullets, bulletId)) {
        if (ownerType == 0) {
            SoundEffectPlayer::getInstance().play("shoot", 20.f, 1.f);
        }
    }
}
