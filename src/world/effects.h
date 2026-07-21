#pragma once
#include <SFML/Graphics.hpp>
#include <vector>

struct Particle {
    sf::Vector2f position;
    sf::Vector2f velocity;
    float maxLifetime;
    float lifetime;
    sf::Color color;
    float size;      // 粒子大小
    float rotation;  // 当前旋转角度
    float rotSpeed;  // 旋转速度
};

class ParticleSystem {
public:
    std::vector<Particle> particles;

    // 发射粒子
    // pos: 出生基础位置
    // emitterVelocity: 继承的速度
    // direction: 喷射基础方向(被归一化的向量)
    // spreadAngle: 散射角度(度数)
    // baseSpeed: 喷射相对速度
    // speedVar: 速度波动范围
    // count: 喷射的粒子数
    // avgLifetime: 平均存活时间
    // countAndColor: (可按需添加颜色)
    void emit(sf::Vector2f pos, sf::Vector2f emitterVelocity, sf::Vector2f direction, float spreadAngle, float baseSpeed, float speedVar, int count, float avgLifetime, float lifeVar, sf::Color color);

    void update(float dt);
    void draw(sf::RenderWindow& window) const;
};

// ParticleSystem 现在由 Game/PlayingState 持有，通过依赖注入访问。
// 需要发射粒子的类通过构造函数或 setter 接收 ParticleSystem*。
