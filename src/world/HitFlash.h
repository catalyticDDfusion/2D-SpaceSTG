#pragma once
#include <SFML/Graphics.hpp>
#include <vector>

// ============================================================
// HitFlashSystem — 命中瞬间的短命表现层闪光
// ============================================================
// 位置按 origin + inheritedVelocity × age 解析求出：继承被击中甲片的初速度，
// 不绑定任何可能跨帧失效的指针。只负责视觉，不参与物理。
class HitFlashSystem {
public:
    void spawn(sf::Vector2f worldPos, sf::Vector2f inheritedVelocity,
               float depositedEnergy_J);
    void update(float dt);
    void draw(sf::RenderTarget& target) const;
    void clear();

private:
    struct Flash {
        sf::Vector2f origin;
        sf::Vector2f velocity;
        float age = 0.f;
        float brightnessIndex = 0.f;
    };

    std::vector<Flash> m_flashes;
    mutable sf::VertexArray m_vertices{sf::PrimitiveType::Triangles};
};
