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

// 渐变曳光条带：整条线性 alpha，头(pts[0])亮→尾(pts[4])归零。
// 用于"当前头 + 4 个历史点"的子弹曳光（alpha 沿 100/75/50/25/0）。
struct BatchedRibbon {
    sf::Vector2f pts[5];
    std::uint8_t alpha[5];   // 0..255, 按 pts 从新到旧排列
    sf::Color color = sf::Color::White;
    float width     = 8.f;
};

class BloomRenderer {
public:
    // ---- 逐源参数 ----
    float coreFraction   = 0.12f;  // 光晕占比
    float glowBrightness = 1.0f;   // 亮度倍率
    float excessScale    = 1.5f;   // 功率→范围
    float zoomPower      = -0.9f;

    // ---- 批量参数 ----
    float batchRadius      = 8.f;
    float batchGaussSigma  = 2.2f;   // 高斯模糊 σ (RT 像素)
    float batchBlurGain    = 1.5f;   // 模糊结果亮度增益 (对抗能量摊薄变淡)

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
    // ---- 批量渐变条带 (历史多点曳光, 线性 alpha) ----
    void addBatchedRibbon(const sf::Vector2f (&pts)[5],
                          const std::uint8_t (&alpha)[5],
                          sf::Color color = sf::Color::White,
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
    std::vector<BatchedRibbon> m_ribbons;

    mutable sf::Shader m_shader;
    mutable bool       m_inited = false;

    mutable sf::RenderTexture m_batchTex;      // 几何源 (spot/trail/ribbon)
    mutable sf::RenderTexture m_blurTex;       // 水平高斯中间缓冲 (可分离 blur)
    mutable sf::Shader        m_batchBlurShader;  // 方向性高斯 (loadFromMemory)
    mutable bool              m_batchInited = false;
};
