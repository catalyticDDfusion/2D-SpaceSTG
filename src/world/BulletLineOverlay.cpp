#include "BulletLineOverlay.h"
#include "../entities/Bullet.h"

void BulletLineOverlay::draw(sf::RenderWindow& window,
                             const std::vector<Bullet>& bullets) {
    m_lines.clear();
    for (const auto& b : bullets) {
        if (!b.IsAlive()) continue;
        const sf::Color color = (b.getOwnerType() == 0)
            ? sf::Color::White
            : sf::Color::Red;
        m_lines.append(sf::Vertex{b.GetPosition(), color});
        m_lines.append(sf::Vertex{b.getTrailTail(), color});
    }
    if (m_lines.getVertexCount() > 0) window.draw(m_lines);
}
