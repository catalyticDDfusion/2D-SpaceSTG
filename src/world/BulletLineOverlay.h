#pragma once
#include <SFML/Graphics/VertexArray.hpp>
#include <SFML/Graphics/RenderWindow.hpp>
#include <vector>

class Bullet;

// ============================================================
// BulletLineOverlay — Tab 按住时的子弹 1px 线叠加层
// ============================================================
class BulletLineOverlay {
public:
    void draw(sf::RenderWindow& window, const std::vector<Bullet>& bullets);

private:
    sf::VertexArray m_lines{sf::PrimitiveType::Lines};
};
