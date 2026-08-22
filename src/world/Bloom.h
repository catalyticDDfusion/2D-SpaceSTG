#pragma once
#include <SFML/Graphics.hpp>
#include <vector>

struct BloomSource {
    sf::Vector2f worldPos;
    float brightness = 0.f;
    float radius     = 50.f;
    sf::Color tint   = {180, 130, 255, 255};
};

struct BatchedGlow {
    sf::Vector2f worldPos;
    float brightness = 0.f;
    sf::Color color  = sf::Color::White;
};

struct BatchedTrail {
    sf::Vector2f from, to;
    float brightness = 0.f;
    sf::Color color  = sf::Color::White;
    float width      = 8.f;   // 曳光半宽 (世界单位)
};

class BloomRenderer {
public:
    // ---- 逐源参数 ----
    float coreFraction   = 0.12f;  // 光晕占比
    float glowBrightness = 1.0f;   // 亮度倍率
    float excessScale    = 1.5f;   // 功率→范围
    float zoomPower      = -0.9f;

    // ---- 批量参数 ----
    float batchRadius   = 8.f;
    float batchBlurPx   = 2.5f;

    // ---- 逐源 ----
    void add(const BloomSource& src);
    void draw(sf::RenderTarget& target);

    // ---- 批量点 ----
    void addBatched(sf::Vector2f worldPos, float brightness,
                    sf::Color color = sf::Color::White);
    // ---- 批量线 (曳光弹拖尾) ----
    void addBatchedLine(sf::Vector2f from, sf::Vector2f to,
                        float brightness, sf::Color color = sf::Color::White,
                        float width = 8.f);

    void drawBatched(sf::RenderTarget& target);
    void clear();
    static float computeViewZoom(const sf::RenderTarget& target);

    /// 窗口 resize 后调用：重建批量 RT，使模糊分辨率跟随窗口
    void resetRT() { m_batchInited = false; }

private:
    std::vector<BloomSource> m_sources;
    std::vector<BatchedGlow> m_batched;
    std::vector<BatchedTrail> m_trails;

    mutable sf::Shader m_shader;
    mutable bool       m_inited = false;

    mutable sf::RenderTexture m_batchTex;
    mutable sf::Shader        m_batchBlurShader;
    mutable bool              m_batchInited = false;
};
