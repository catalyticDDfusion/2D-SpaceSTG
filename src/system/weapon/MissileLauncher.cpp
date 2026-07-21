#include "MissileLauncher.h"
#include "MissileMagazine.h"
#include "../../entities/missile.h"
#include "../../world/music.h"
#include <cmath>

MissileLauncher::MissileLauncher(float cooldown_s, int ownerType)
    : m_cooldown(cooldown_s), m_ownerType(ownerType)
{
}

bool MissileLauncher::tryLaunch(float dt,
                                 sf::Vector2f hostPos, sf::Vector2f hostVel,
                                 Body* target,
                                 const LaunchCommand& cmdOverrides,
                                 std::vector<Missile>& missiles) {
    m_timer += dt;
    if (m_timer < m_cooldown) return false;
    if (!m_alive) return false;
    if (!m_magazine) return false;
    if (!target) return false;

    if (!m_magazine->canSpend(1)) return false;

    const MissileAmmoType& ammo = m_magazine->getAmmoType();

    // 合并发射指令：cmdOverrides 优先，fallback 到弹种默认
    LaunchCommand finalCmd;
    finalCmd.target          = target;
    finalCmd.guidance        = cmdOverrides.target
        ? cmdOverrides.guidance   : ammo.defaultGuidance;
    finalCmd.navGain         = cmdOverrides.target
        ? cmdOverrides.navGain    : ammo.defaultNavGain;
    finalCmd.fuze            = cmdOverrides.target
        ? cmdOverrides.fuze       : ammo.defaultFuze;
    finalCmd.proxDist        = cmdOverrides.target
        ? cmdOverrides.proxDist   : ammo.defaultProxDist;
    finalCmd.contactStandoff = cmdOverrides.target
        ? cmdOverrides.contactStandoff : ammo.defaultStandoff;

    finalCmd.target = target;

    missiles.emplace_back(hostPos, hostVel, m_ownerType,
                           target, ammo, finalCmd);

    m_magazine->spend(ammo.ammoPerShot);
    m_timer = 0.f;

    if (m_ownerType == 0) {
        SoundEffectPlayer::getInstance().play("launch", 120.f, 1.f);
    }

    return true;
}
