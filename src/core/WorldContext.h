#pragma once
#include <vector>
#include <list>
#include <SFML/Graphics.hpp>

// 前向声明
class ShipPlayer;
class ShipEnemy;
class Bullet;
class Missile;
class ParticleSystem;

// ============================================================
// WorldContext — 统一实体更新接口的上下文
// ============================================================
// 替代原来各实体 update 方法的不同重型签名。
// 实体根据自己需要从 ctx 中取数据，而不是 Game 逐个传参。
// ============================================================

struct WorldContext {
    ShipPlayer*   player    = nullptr;
    std::vector<Bullet>*   bullets   = nullptr;
    std::vector<Missile>*  missiles  = nullptr;
    std::list<ShipEnemy>*  enemies   = nullptr;
    int*           bulletId  = nullptr;
    const sf::RenderWindow* window = nullptr;
    ParticleSystem* particles = nullptr;
};
