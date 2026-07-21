#pragma once
#include <list>
#include <SFML/System/Vector2.hpp>
#include "../shipyard/ShipConfig.h"

class ShipPlayer;
class ShipEnemy;

// ============================================================
// WaveManager — 敌人生成波次管理
// ============================================================

class WaveManager {
public:
    struct WaveConfig {
        int   enemyCount      = 5;
        float spawnRadiusMin  = 200.f;
        float spawnRadiusMax  = 2000.f;
        bool  resetPlayerFuel = true;
    };

    WaveManager() = default;

    void setConfig(const WaveConfig& cfg) { m_config = cfg; }
    const WaveConfig& getConfig() const   { return m_config; }

    /// 设置敌人舰船配置
    void setEnemyShipConfig(const ShipConfig& cfg) { m_enemyCfg = cfg; }

    /// 每帧检查：如果敌人全灭则生成新一波
    bool update(const std::list<ShipEnemy>& enemies, ShipPlayer& player,
                std::list<ShipEnemy>& outNewEnemies);

    /// 强制生成一波
    void forceSpawn(ShipPlayer& player, std::list<ShipEnemy>& outEnemies);

    int  getCurrentWave() const { return m_currentWave; }

private:
    WaveConfig m_config;
    ShipConfig m_enemyCfg;
    int m_currentWave = 0;
};
