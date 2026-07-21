#include "effects.h"
#include <cmath>
#include <cstdlib>

// 简单的随机浮点数生成器 [-1, 1]
float randomFloat() {
    return (rand() / (float)RAND_MAX) * 2.f - 1.f;
}

const float PI = 3.14159265f;

void ParticleSystem::emit(sf::Vector2f pos, sf::Vector2f emitterVelocity, sf::Vector2f direction, float spreadAngle, float baseSpeed, float speedVar, int count, float avgLifetime, float lifeVar, sf::Color color) {
    // 基准角度
    float baseAngle = std::atan2(direction.y, direction.x);

    for (int i = 0; i < count; ++i) {
        Particle p;

        // 1. 位置微小抖动
        sf::Vector2f posOffset(randomFloat() * 5.f, randomFloat() * 5.f);
        p.position = pos + posOffset;

        // 2. 角度散射
        float angleOffset = (randomFloat() * spreadAngle) * (PI / 180.f); 
        float finalAngle = baseAngle + angleOffset;
        sf::Vector2f emitDir(std::cos(finalAngle), std::sin(finalAngle));

        // 3. 速度差异
        float finalSpeed = baseSpeed + randomFloat() * speedVar;
        sf::Vector2f relativeVelocity = emitDir * finalSpeed;

        // 4. 矢量叠加 (继承发射器的一部分速度，这里以100%继承为例)
        p.velocity = emitterVelocity + relativeVelocity;

        // 5. 寿命方差
        p.maxLifetime = avgLifetime + randomFloat() * lifeVar;
        p.maxLifetime = std::max(0.1f, p.maxLifetime);
        p.lifetime = p.maxLifetime;

        p.color = color;

        // 6. 大小与随机初始旋转（防止死板）
        p.size = 3.f + (randomFloat() + 1.f) * 2.f; // 3-7 像素随机
        p.rotation = (randomFloat() + 1.f) * 180.f; // 0-360度随机初始角
        p.rotSpeed = randomFloat() * 360.f;        // 随机旋转速度

        particles.push_back(p);
    }
}

void ParticleSystem::update(float dt) {
    for (auto it = particles.begin(); it != particles.end(); ) {
        it->lifetime -= dt;
        if (it->lifetime <= 0.f) {
            it = particles.erase(it);
        } else {
            it->position += it->velocity * dt;
            it->rotation += it->rotSpeed * dt; // 旋转更新
            ++it;
        }
    }
}

#include <cstdint>

void ParticleSystem::draw(sf::RenderWindow& window) const {
    // 使用 RectangleShape 绘制方形粒子，支持旋转和尺寸
    sf::RectangleShape shape;
    for (const auto& p : particles) {
        shape.setSize({p.size, p.size});
        shape.setOrigin({p.size / 2.f, p.size / 2.f}); // 设置中心为旋转原点
        shape.setPosition(p.position);
        shape.setRotation(sf::degrees(p.rotation)); // SFML 3 使用 sf::degrees

        sf::Color c = p.color;
        // 随生命周期淡出
        c.a = static_cast<std::uint8_t>(255 * (p.lifetime / p.maxLifetime));
        shape.setFillColor(c);

        window.draw(shape);
    }
}
