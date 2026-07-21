#pragma once
#include "../system/armor/ArmorMaterial.h"
#include <SFML/Graphics.hpp>

class BloomRenderer;

class Bullet {
public:
    Bullet(sf::Vector2f pos, sf::Vector2f vel, int id,
           float mass, int ownerType, sf::Color color = sf::Color::Yellow,
           float initialAngle = -1e9f, int penetrationLevel = 0);

    void update(float deltaTime);
    void draw(sf::RenderWindow& window) const;

    // --- 光晕 ---
    void addBloom(BloomRenderer& bloom) const;

    // --- 碰撞系统接口 ---
    sf::FloatRect GetAABB() const;
    sf::Vector2f  GetPosition()         const { return position; }
    sf::Vector2f  GetVelocity()         const { return velocity; }
    sf::Vector2f  GetPrevPosition()     const { return prevPos; }
    int           GetPenetrationLevel() const { return penetrationLevel; }
    bool          IsAlive()             const { return active; }
    void          Kill()                      { active = false; }

    // --- 新伤害系统 ---
    float GetMass() const { return mass; }
    DamagePacket GetDamagePacket() const;

    int   getId()        const { return Id; }
    int   getOwnerType() const { return ownerType; }

    bool active = true;

private:
    sf::RectangleShape shape;
    sf::Vector2f position;
    sf::Vector2f prevPos;            // 上帧位置 (轨迹AABB)
    sf::Vector2f velocity;
    sf::Color  m_color;              // 弹体颜色 (曳光用)
    float mass;
    int   Id;
    int   ownerType;
    int   penetrationLevel = 0;
    float mTime = 6.f;

    static constexpr float RADIUS = 3.f;
};
