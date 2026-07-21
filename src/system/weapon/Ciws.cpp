#include "Ciws.h"
#include "../../entities/Missile.h"
#include "../../entities/Bullet.h"
#include "../../world/Nagv.h"
#include "../../world/music.h"
#include <cmath>

Ciws::Ciws(const AmmoType& ammo, int capacity, float cooldown,
           int owner, float closingTime, float muzzleDist)
    : gun(cooldown, muzzleDist, owner)
    , ownerType(owner)
    , minClosingTime(closingTime)
{
    gun.addAmmoSlot(ammo, capacity);
}

void Ciws::update(float deltaTime, sf::Vector2f hostPos, sf::Vector2f hostVel,
                   std::vector<Missile>& missiles, std::vector<Bullet>& bullets,
                   int& bulletId) {
    // --- 扫描威胁最大的导弹 ---
    Missile* targetMissile = nullptr;
    float bestClosingTime = minClosingTime;
    float bulletSpeed = gun.getBulletSpeed();

    for (auto& m : missiles) {
        if (m.isDead() || m.ownerType == ownerType) continue;

        sf::Vector2f relPos = m.getPosition() - hostPos;
        sf::Vector2f relVel = m.getVelocity() - hostVel;

        // 点乘: 正值=远离, 负值=靠近
        if (relPos.x * relVel.x + relPos.y * relVel.y >= 0) continue;

        float dist = std::sqrt(relPos.x * relPos.x + relPos.y * relPos.y);
        if (dist < 0.001f) continue;

        float closingTime = dist / std::sqrt(relVel.x * relVel.x + relVel.y * relVel.y);
        if (closingTime < bestClosingTime) {
            targetMissile = &m;
            bestClosingTime = closingTime;
        }
    }

    if (!targetMissile) return;

    // --- 预判瞄准 ---
    sf::Vector2f aimDir = perpPropUnitVector(
        hostPos, hostVel,
        targetMissile->getPosition(), targetMissile->getVelocity(),
        bulletSpeed);

    if (aimDir.x == 0.f && aimDir.y == 0.f) return;

    // --- 开火 ---
    if (gun.tryFire(deltaTime, hostPos, hostVel, aimDir, bullets, bulletId)) {
        if (ownerType == 0) {
            SoundEffectPlayer::getInstance().play("shoot", 20.f, 1.f);
        }
    }
}
