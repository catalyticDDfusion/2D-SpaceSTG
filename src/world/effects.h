#pragma once
#include <SFML/Graphics.hpp>
#include <vector>

struct Particle {
    sf::Vector2f position;
    sf::Vector2f velocity;
    float maxLifetime;
    float lifetime;
    sf::Color color;
    float size;      // 光晕半宽（★屏幕像素，不是世界单位；见 ParticleSystem::draw）
};

class ParticleSystem {
public:
    std::vector<Particle> particles;

    void emit(sf::Vector2f pos, sf::Vector2f emitterVelocity, sf::Vector2f direction, float spreadAngle, float baseSpeed, float speedVar, int count, float avgLifetime, float lifeVar, sf::Color color, sf::Color colorMax = sf::Color::Transparent);

    void update(float dt);
    void updateKinematics(float dt);

    void draw(sf::RenderTarget& target) const;

private:
    // ★ 持久化顶点缓冲：每帧只改内容、不重新分配（复用 capacity）。
    mutable sf::VertexArray m_quadBuf{sf::PrimitiveType::Triangles};
};

// 共享加法光晕贴图（粒子与命中闪光共用）：64²，中心亮、边缘透明。
const sf::Texture& sharedGlowTexture();

// ParticleSystem 由 Game/PlayingState 持有，通过依赖注入访问。
