#include "Ciws.h"
#include "../../entities/Missile.h"
#include "../../entities/Bullet.h"
#include "../../world/Nagv.h"        // perpPropUnitVector (比例导引) / predictiveInterceptVector
#include "../../world/music.h"
#include <cmath>
#include <algorithm>

namespace {
// CIWS 定时引信提前量 (s)：装订时间 = 预计命中时间 − 本值（用户定）。
constexpr float kCiwsFuseLead_s = 0.2f;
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
    // —— 目标由 FireControl 指定 ——
    if (!target || target->isDead()) return;
    if (!isAlive()) return;   // 绑定模块后含模块摧毁检查

    // 绑定模块后从炮台挂架位置射击（炮台实际位置）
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

    // —— 定时引信装订时间（只对带战斗部的 CIWS 弹种有意义；其余弹种是死值）——
    //   口径与主炮一致：|拦截向量| = 弹速 × t_hit（见 ShipEntity::fireWeapons），
    //   再减去提前量 → 爆点落在预计命中点之前。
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
            SoundEffectPlayer::getInstance().play("shoot", 20.f, 1.f);
        }
    }
}
