#pragma once
#include <SFML/Graphics.hpp>
#include <vector>
#include <cstdint>

struct BloomSource {
    sf::Vector2f worldPos;
    float brightness = 0.f;
    float radius     = 50.f;
    sf::Color tint   = {180, 130, 255, 255};
};


// 单段曳光：pts[0]=头，pts[1]=尾。
struct BatchedRibbon {
    sf::Vector2f pts[2];
    std::uint8_t alpha[2];   // 0..255, 按 pts 从头到尾排列
    sf::Color color = sf::Color::White;
    float width     = 8.f;
};

class BloomRenderer {
public:
    float coreFraction   = 0.12f;  // 光晕占比
    float glowBrightness = 1.0f;   // 亮度倍率
    float excessScale    = 1.5f;   // 功率→范围
    float zoomPower      = -0.35f;   // 曳光只作命中光效，弱化对视野缩放的补偿

    float batchGaussSigma  = 2.2f;   // 高斯模糊 σ (RT 像素)
    float batchBlurGain    = 1.5f;

    void add(const BloomSource& src);
    void draw(sf::RenderTarget& target);

    void addBatchedRibbon(const sf::Vector2f (&pts)[2],
                          const std::uint8_t (&alpha)[2],
                          sf::Color color = sf::Color::White,
                          float width = 8.f);

    void drawBatched(sf::RenderTarget& target);
    void clear();
    static float computeViewZoom(const sf::RenderTarget& target);

    void resetRT() { m_batchInited = false; }

private:
    std::vector<BloomSource> m_sources;
    std::vector<BatchedRibbon> m_ribbons;
    // 跨帧复用（resize 缩容不释放容量）。
    sf::VertexArray m_ribbonVerts{sf::PrimitiveType::Triangles};

    mutable sf::Shader m_shader;
    mutable bool       m_inited = false;

    mutable sf::RenderTexture m_batchTex;      // 几何源 (ribbon)
    mutable sf::RenderTexture m_blurTex;       // 水平高斯中间缓冲 (可分离 blur)
    mutable sf::Shader        m_batchBlurShader;  // 方向性高斯 (loadFromMemory)
    mutable bool              m_batchInited = false;
};
