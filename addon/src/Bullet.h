#pragma once
#include <SFML/Graphics.hpp>

/// @brief 子弹实体 —— 携带穿甲等级与伤害值
class Bullet
{
public:
    Bullet(const sf::Vector2f& pos, const sf::Vector2f& velocity,
           int penetrationLevel = 2, float damage = 25.0f)
        : m_prevPos(pos)
        , m_pos(pos)
        , m_velocity(velocity)
        , m_penetrationLevel(penetrationLevel)
        , m_damage(damage)
    {}

    void Update(float dt)
    {
        m_prevPos = m_pos;
        m_pos += m_velocity * dt;
    }

    bool IsAlive() const { return m_alive; }
    void Kill()          { m_alive = false; }

    sf::Vector2f GetPrevPosition()     const { return m_prevPos; }
    sf::Vector2f GetPosition()         const { return m_pos; }
    sf::Vector2f GetVelocity()         const { return m_velocity; }
    int          GetPenetrationLevel() const { return m_penetrationLevel; }
    float        GetDamage()           const { return m_damage; }

    /// 子弹运动路径的 AABB（含半径余量），用于粗筛
    sf::FloatRect GetAABB() const
    {
        float minX = std::min(m_prevPos.x, m_pos.x) - RADIUS;
        float minY = std::min(m_prevPos.y, m_pos.y) - RADIUS;
        float maxX = std::max(m_prevPos.x, m_pos.x) + RADIUS;
        float maxY = std::max(m_prevPos.y, m_pos.y) + RADIUS;
        return sf::FloatRect({minX, minY}, {maxX - minX, maxY - minY});
    }

    void Draw(sf::RenderWindow& window) const
    {
        sf::CircleShape shape(RADIUS);
        // 高穿甲弹用金色区分
        if (m_penetrationLevel >= 5)
            shape.setFillColor(sf::Color(255, 200, 50));
        else
            shape.setFillColor(sf::Color::White);
        shape.setOrigin({RADIUS, RADIUS});
        shape.setPosition(m_pos);
        window.draw(shape);
    }

    /// 判断子弹是否飞出屏幕
    bool IsOffScreen(const sf::RenderWindow& window) const
    {
        auto sz = window.getSize();
        return m_pos.x < -50 || m_pos.x > sz.x + 50 ||
               m_pos.y < -50 || m_pos.y > sz.y + 50;
    }

private:
    sf::Vector2f m_prevPos;
    sf::Vector2f m_pos;
    sf::Vector2f m_velocity;
    int          m_penetrationLevel = 2;
    float        m_damage           = 25.0f;
    bool         m_alive            = true;

    static constexpr float RADIUS = 3.0f;
};
