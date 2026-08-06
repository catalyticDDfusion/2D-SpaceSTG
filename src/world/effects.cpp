#include "effects.h"
#include <cmath>
#include <cstdlib>

// 简单的随机浮点数生成器 [-1, 1]
float randomFloat() {
    return (rand() / (float)RAND_MAX) * 2.f - 1.f;
}

const float PI = 3.14159265f;

void ParticleSystem::emit(sf::Vector2f pos, sf::Vector2f emitterVelocity, sf::Vector2f direction, float spreadAngle, float baseSpeed, float speedVar, int count, float avgLifetime, float lifeVar, sf::Color color) {
    // ★ 全局数量上限：爆炸/烧蚀同时爆发时防止 vector 无限增长
    static const size_t kMaxParticles = 2000;

    // 基准角度
    float baseAngle = std::atan2(direction.y, direction.x);

    for (int i = 0; i < count; ++i) {
        if (particles.size() >= kMaxParticles) break;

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
    // swap-and-pop：死粒子换到末尾再删除，避免中段 erase 的 O(n²) 搬移
    for (size_t i = 0; i < particles.size(); ) {
        particles[i].lifetime -= dt;
        if (particles[i].lifetime <= 0.f) {
            particles[i] = particles.back();
            particles.pop_back();
        } else {
            particles[i].position += particles[i].velocity * dt;
            particles[i].rotation += particles[i].rotSpeed * dt; // 旋转更新
            ++i;
        }
    }
}

#include <cstdint>

void ParticleSystem::draw(sf::RenderWindow& window) const {
    // ★ 单次 VertexArray 批渲染（每粒子一个 quad = 2 三角形 = 6 顶点），
    //   替代逐粒子 draw call。SFML 3 无 Quads，用 Triangles 拼四边形。
    if (particles.empty()) return;

    sf::VertexArray quads(sf::PrimitiveType::Triangles, particles.size() * 6);
    const float radPerDeg = 3.14159265f / 180.f;
    const int quadIdx[6] = {0, 1, 2,  0, 2, 3};

    size_t vi = 0;
    for (const auto& p : particles) {
        float s = p.size * 0.5f;
        float rot = p.rotation * radPerDeg;
        float c = std::cos(rot), sn = std::sin(rot);

        sf::Color col = p.color;
        // 随生命周期淡出
        col.a = static_cast<std::uint8_t>(255 * (p.lifetime / p.maxLifetime));

        const sf::Vector2f corners[4] = {{-s, -s}, {s, -s}, {s, s}, {-s, s}};
        for (int k = 0; k < 6; ++k) {
            const sf::Vector2f& cr = corners[quadIdx[k]];
            quads[vi].position = p.position + sf::Vector2f(
                cr.x * c - cr.y * sn,
                cr.x * sn + cr.y * c);
            quads[vi].color = col;
            ++vi;
        }
    }
    window.draw(quads);
}
