#pragma once
#include <SFML/Graphics.hpp>
#include <vector>
#include <cstdint>

// 单段曳光：pts[0]=头，pts[1]=尾。
struct BatchedRibbon {
    sf::Vector2f pts[2];
    std::uint8_t alpha[2];   // 0..255, 按 pts 从头到尾排列
    sf::Color color = sf::Color::White;
    float width     = 8.f;
};

class BloomRenderer {
public:
    float zoomPower      = -0.35f;   // 曳光只作命中光效，弱化对视野缩放的补偿

    void addBatchedRibbon(const sf::Vector2f (&pts)[2],
                          const std::uint8_t (&alpha)[2],
                          sf::Color color = sf::Color::White,
                          float width = 8.f);

    void drawBatched(sf::RenderTarget& target);
    void clear();
    static float computeViewZoom(const sf::RenderTarget& target);

private:
    std::vector<BatchedRibbon> m_ribbons;
    // 跨帧复用（resize 缩容不释放容量）：软边丝带 + 高亮芯线。
    sf::VertexArray m_ribbonVerts{sf::PrimitiveType::Triangles};
    sf::VertexArray m_ribbonCoreVerts{sf::PrimitiveType::Lines};
};
