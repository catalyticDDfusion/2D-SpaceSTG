#pragma once
#include <SFML/Graphics.hpp>

/// @brief 命中特效 —— 一个扩散 + 淡出的圆
class HitEffect
{
public:
    HitEffect(const sf::Vector2f& worldPos)
        : m_pos(worldPos)
    {}

    void Update(float dt)
    {
        m_lifetime += dt;
        if (m_lifetime >= m_maxLifetime)
            m_alive = false;
    }

    bool IsAlive() const { return m_alive; }

    void Draw(sf::RenderWindow& window) const
    {
        float progress = m_lifetime / m_maxLifetime;          // 0 → 1
        float radius   = m_startRadius + progress * (m_endRadius - m_startRadius);
        float alpha    = 255.0f * (1.0f - progress);          // 255 → 0

        sf::CircleShape shape(radius);
        shape.setOrigin({radius, radius});
        shape.setPosition(m_pos);
        shape.setFillColor(sf::Color(255, 200, 50, static_cast<std::uint8_t>(alpha)));
        shape.setOutlineThickness(1.0f);
        shape.setOutlineColor(sf::Color(255, 100, 0, static_cast<std::uint8_t>(alpha * 0.5f)));
        window.draw(shape);
    }

private:
    sf::Vector2f m_pos;
    float        m_lifetime = 0.0f;

    static constexpr float m_maxLifetime = 0.4f;
    static constexpr float m_startRadius = 4.0f;
    static constexpr float m_endRadius   = 20.0f;
    bool m_alive = true;
};
