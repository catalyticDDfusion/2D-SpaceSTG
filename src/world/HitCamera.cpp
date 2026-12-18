#include "HitCamera.h"
#include "BattleWorld.h"
#include <algorithm>

HitCameraSystem& HitCameraSystem::getInstance() {
    static HitCameraSystem s;
    return s;
}

void HitCameraSystem::update(float dt, const BattleWorld& world) {
    m_enemyArmors.clear();
    m_enemyArmors.reserve(world.enemies.size());
    for (const ShipEnemy& enemy : world.enemies)
        if (!enemy.isWreck()) m_enemyArmors.push_back(&enemy.armor);

    if (!m_current) return;
    m_timeLeft -= std::max(dt, 0.f);
    if (m_timeLeft > 0.f) return;

    if (m_pending.empty()) {
        m_current = nullptr;
        m_timeLeft = 0.f;
        return;
    }
    m_current = m_pending.front();
    m_pending.erase(m_pending.begin());
    m_timeLeft = kLockSeconds;
}

void HitCameraSystem::notifyHit(const ArmorSystem* armor) {
    if (!armor || std::find(m_enemyArmors.begin(), m_enemyArmors.end(), armor) == m_enemyArmors.end())
        return;

    if (!m_current) {
        m_current = armor;
        m_timeLeft = kLockSeconds;
        m_pending.clear();
        return;
    }
    if (armor == m_current) {
        m_timeLeft = kLockSeconds;
        return;
    }
    if (std::find(m_pending.begin(), m_pending.end(), armor) == m_pending.end())
        m_pending.push_back(armor);
}

void HitCameraSystem::clear() {
    m_enemyArmors.clear();
    m_pending.clear();
    m_current = nullptr;
    m_timeLeft = 0.f;
}
