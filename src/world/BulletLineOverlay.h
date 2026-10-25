#pragma once
#include <SFML/Graphics/VertexArray.hpp>
#include <SFML/Graphics/RenderWindow.hpp>
#include <vector>

class Bullet;

// ============================================================
// BulletLineOverlay — Tab 按住时的子弹 1px 线叠加层
// ============================================================
// 独立于 Bloom：只遍历 world.bullets（不是 world.fragments），
// 起点/终点与曳光一致（position / m_prevPos + m_trailRef）。
// 玩家白色、敌方红色；一条线 1px。
class BulletLineOverlay {
public:
    void draw(sf::RenderWindow& window, const std::vector<Bullet>& bullets);

private:
    sf::VertexArray m_lines{sf::PrimitiveType::Lines};
};
