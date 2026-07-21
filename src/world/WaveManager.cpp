#include "WaveManager.h"
#include "../entity/ShipPlayer.h"
#include "../entity/ShipEnemy.h"
#include <algorithm>
#include <cstdlib>

bool WaveManager::update(const std::list<ShipEnemy>& enemies, ShipPlayer& player,
                          std::list<ShipEnemy>& outNewEnemies) {
    if (!std::all_of(enemies.begin(), enemies.end(),
                     [](const ShipEnemy& e) { return e.isDead(); }))
        return false;

    outNewEnemies.clear();

    sf::Vector2f playerPos = player.getPosition();
    sf::Vector2f playerVel  = player.getVelocity();

    for (int i = 0; i < m_config.enemyCount; ++i) {
        float x = static_cast<float>(rand() % static_cast<int>(m_config.spawnRadiusMax - m_config.spawnRadiusMin)
                                     + static_cast<int>(m_config.spawnRadiusMin));
        float y = static_cast<float>(rand() % static_cast<int>(m_config.spawnRadiusMax - m_config.spawnRadiusMin)
                                     + static_cast<int>(m_config.spawnRadiusMin));
        outNewEnemies.emplace_back(m_enemyCfg,
            sf::Vector2f(x, y) + playerPos,
            playerVel);
    }

    if (m_config.resetPlayerFuel) {
        player.ResetFuel();
    }

    ++m_currentWave;
    return true;
}

void WaveManager::forceSpawn(ShipPlayer& player, std::list<ShipEnemy>& outEnemies) {
    sf::Vector2f playerPos = player.getPosition();
    sf::Vector2f playerVel  = player.getVelocity();

    for (int i = 0; i < m_config.enemyCount; ++i) {
        float x = static_cast<float>(rand() % 2000 + 200);
        float y = static_cast<float>(rand() % 1600 + 200);
        outEnemies.emplace_back(m_enemyCfg,
            sf::Vector2f(x, y) + playerPos,
            playerVel);
    }
    ++m_currentWave;
}
