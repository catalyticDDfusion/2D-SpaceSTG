#include "Gun.h"
#include "../../entities/Bullet.h"
#include <cmath>

Gun::Gun(float cd, float mzd, int owner)
    : cooldown(cd), muzzleDist(mzd), ownerType(owner)
{
    if (cooldown < 0.001f) cooldown = 0.001f;
}

Gun::Gun(float cd, float mzd, int owner,
         const std::vector<AmmoSlot>& slots)
    : cooldown(cd), muzzleDist(mzd), ownerType(owner)
{
    if (cooldown < 0.001f) cooldown = 0.001f;
    for (const auto& s : slots)
        addAmmoSlot(s.ammo, s.capacity);
}

const AmmoType* Gun::getAmmoTypePtr() const {
    if (m_currentSlot < 0 || m_currentSlot >= static_cast<int>(m_slots.size()))
        return nullptr;
    if (!m_slots[m_currentSlot].isAlive) return nullptr;
    return &m_slots[m_currentSlot].ammoType;
}

float Gun::getBulletSpeed() const {
    auto* ammo = getAmmoTypePtr();
    return ammo ? ammo->bulletSpeed : 1000.f;
}

bool Gun::tryFire(float dt,
                   sf::Vector2f hostPos, sf::Vector2f hostVel,
                   sf::Vector2f aimDir,
                   std::vector<Bullet>& bullets, int& bulletId) {
    timer += dt;

    if (timer < cooldown) return false;
    if (!m_alive) return false;

    float lenSq = aimDir.x * aimDir.x + aimDir.y * aimDir.y;
    if (lenSq < 0.0001f) return false;

    // 检查当前槽位弹药
    auto* ammo = getAmmoTypePtr();
    if (!ammo) return false;
    int perShot = ammo->ammoPerShot;
    if (m_slots[m_currentSlot].current < perShot) return false;

    float bulletSpeed = ammo->bulletSpeed;
    float mass        = ammo->mass;
    int   penLevel    = ammo->penetrationLevel;
    sf::Color color   = ammo->color;

    sf::Vector2f bulletVel = aimDir * bulletSpeed + hostVel;
    sf::Vector2f muzzlePos = hostPos + aimDir * muzzleDist;
    float shotAngle = std::atan2(aimDir.y, aimDir.x) * 180.f / 3.14159265f + 90.f;

    bullets.emplace_back(muzzlePos, bulletVel, bulletId++,
                         mass, ownerType, color, shotAngle, penLevel);

    m_slots[m_currentSlot].current -= perShot;
    timer = 0.f;
    return true;
}
