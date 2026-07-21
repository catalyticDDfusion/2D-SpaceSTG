#include "Bullet.h"
#include "../world/Bloom.h"
#include <cmath>

Bullet::Bullet(sf::Vector2f pos, sf::Vector2f vel, int id,
               float mass, int ownerType, sf::Color color,
               float initialAngle, int penetrationLevel)
    : position(pos), prevPos(pos)
    , velocity(vel + sf::Vector2f(rand() % 30 - 15, rand() % 30 - 15))
    , Id(id), mass(mass), ownerType(ownerType)
    , m_color(color), penetrationLevel(penetrationLevel)
{
    shape.setSize(sf::Vector2f(5.f, 15.f));
    shape.setOrigin(sf::Vector2f(2.5f, 7.5f));
    shape.setFillColor(color);
    shape.setPosition(position);

    if (initialAngle > -1e8f) {
        shape.setRotation(sf::degrees(initialAngle));
    } else {
        float a = std::atan2(velocity.y, velocity.x) * 180.f / 3.14159265f;
        shape.setRotation(sf::degrees(a + 90.f));
    }
}

void Bullet::update(float deltaTime) {
    prevPos = position;
    position += velocity * deltaTime;
    shape.setPosition(position);
    mTime -= deltaTime;
    if (mTime <= 0.f) active = false;
}

void Bullet::draw(sf::RenderWindow& window) const {
    window.draw(shape);
}

void Bullet::addBloom(BloomRenderer& bloom) const {
    if (!active) return;
    float base = (ownerType == 0) ? 2.0f : 0.7f;
    // 拖尾线段: prevPos→position, 头亮尾暗
    if (prevPos.x != 0.f || prevPos.y != 0.f)
        bloom.addBatchedLine(prevPos, position, base, m_color);
    else
        bloom.addBatched(position, base, m_color);
}

sf::FloatRect Bullet::GetAABB() const {
    float minX = std::min(prevPos.x, position.x) - RADIUS;
    float minY = std::min(prevPos.y, position.y) - RADIUS;
    float maxX = std::max(prevPos.x, position.x) + RADIUS;
    float maxY = std::max(prevPos.y, position.y) + RADIUS;
    return sf::FloatRect({minX, minY}, {maxX - minX, maxY - minY});
}

DamagePacket Bullet::GetDamagePacket() const {
    float spd = std::sqrt(velocity.x * velocity.x + velocity.y * velocity.y);
    float ke = 0.5f * mass * spd * spd;   // J
    float imp = mass * spd;                // N·s
    return DamagePacket::Kinetic(ke, imp);
}
