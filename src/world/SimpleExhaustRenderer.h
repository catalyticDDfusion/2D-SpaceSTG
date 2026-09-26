#pragma once
#include "../core/Constants.h"   // Const::PI
#include <SFML/Graphics.hpp>
#include <cmath>
#include <vector>

// ============================================================
// SimpleExhaustState — 尾焰数据（物理→渲染桥）
// ============================================================
struct SimpleExhaustState {
    sf::Vector2f nozzlePos;
    sf::Vector2f direction;      // 喷流方向（单位向量，背离船体）
    float length       = 30.f;   // 可见长度（世界单位 m）
    float halfAngleDeg = 45.f;   // 扩散半角（度，默认 45°→全角 90°）
    float nearHalf     = 1.5f;   // 近端(喷口)半宽 = 梯形短边/2（世界单位 m）
    float opacity      = 0.7f;   // 初始透明度 (0~1)
    sf::Color color    = sf::Color::White;
    bool   active      = false;
};

// ── 标准尾焰形状（主发喷管 / RCS 共用同一条规格）──
//   等腰梯形：短边 = 2·halfWidth，长边 = 10×短边，斜边与喷流轴向夹角 30°
//   ⇒ 轴向长 = ((10S − S)/2)/tan30° = 7.794·S（S = 2·halfWidth）。
//   白色；近端 alpha = 64、远端 0（写死，不随油门/节流）。
inline SimpleExhaustState MakeTrapezoidPlume(sf::Vector2f pos, sf::Vector2f dir, float halfWidth) {
    constexpr float kSlantDeg  = 30.f;   // 斜边与喷流轴向夹角
    constexpr float kLongRatio = 10.f;   // 长边 / 短边
    constexpr float kAlpha     = 64.f;   // 近端 alpha (0~255)
    const float shortSide = 2.f * halfWidth;
    SimpleExhaustState es;
    es.nozzlePos    = pos;
    es.direction    = dir;
    es.nearHalf     = halfWidth;
    es.length       = (kLongRatio * shortSide - shortSide) * 0.5f
                    / std::tan(kSlantDeg * Const::PI / 180.f);
    es.halfAngleDeg = kSlantDeg;
    es.opacity      = kAlpha / 255.f;
    es.color        = sf::Color::White;
    es.active       = true;
    return es;
}

// ============================================================
// SimpleExhaustRenderer — 批量尾焰渲染器（RT + blur）
// ============================================================
// 流水线（复用 assets/batch_blur.frag）：
//   Pass 1: 所有尾焰渐变三角形画到 RT（additive blend）
//   Pass 2: RT 用 batch_blur.frag 做 Cauchy 模糊
//   Pass 3: 模糊结果 additive blend 合成到屏幕
// 无论多少尾焰，固定 3 draw calls。
// ============================================================

class SimpleExhaustRenderer {
public:
    float blurSigma = 2.5f;  // 模糊 sigma (px)

    void submit(const SimpleExhaustState& s);
    void drawBatch(sf::RenderTarget& target);
    void clear();

    /// 窗口 resize 后调用：重建 RT，使模糊分辨率跟随窗口
    void resetRT() { m_inited = false; }

private:
    std::vector<SimpleExhaustState> m_exhausts;

    mutable sf::RenderTexture m_rt;
    mutable sf::Shader        m_blurShader;
    mutable bool              m_inited = false;

    void init(const sf::RenderTarget& target);
};
