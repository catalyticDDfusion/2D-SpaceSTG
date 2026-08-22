#include "Bloom.h"
#include <cmath>
#include <algorithm>

// ============================================================
// computeViewZoom
// ============================================================
float BloomRenderer::computeViewZoom(const sf::RenderTarget& target) {
    float w = target.getView().getSize().x;
    if (w <= 0.f) return 1.f;
    return 1600.f / w;
}

// ============================================================
// add / addBatched / clear
// ============================================================
void BloomRenderer::add(const BloomSource& src) {
    if (src.brightness > 0.001f && src.radius > 0.f)
        m_sources.push_back(src);
}

void BloomRenderer::addBatched(sf::Vector2f worldPos, float brightness,
                                sf::Color color) {
    if (brightness > 0.001f)
        m_batched.push_back({worldPos, brightness, color});
}

void BloomRenderer::addBatchedLine(sf::Vector2f from, sf::Vector2f to,
                                    float brightness, sf::Color color,
                                    float width) {
    if (brightness > 0.001f)
        m_trails.push_back({from, to, brightness, color, width});
}

void BloomRenderer::clear() {
    m_sources.clear();
    m_batched.clear();
    m_trails.clear();
}

// ============================================================
// draw — 逐源 Cauchy quad
// ============================================================
void BloomRenderer::draw(sf::RenderTarget& target) {
    if (m_sources.empty()) return;

    if (!m_inited) {
        if (!m_shader.loadFromFile("assets/glow.frag", sf::Shader::Type::Fragment))
            printf("[WARN] glow.frag shader load failed\n");
        m_inited = true;
    }

    float viewZoom = computeViewZoom(target);
    float zoomTerm = std::pow(viewZoom, zoomPower);

    for (const auto& src : m_sources) {
        float r = src.radius * zoomTerm;
        if (r <= 0.f) continue;

        float rawBright = src.brightness * glowBrightness;

        // 光晕 σ: 功率↑ → 范围扩大
        float gSigma = r * coreFraction * (1.f + rawBright * excessScale);
        float clipR  = gSigma * 25.0f;
        if (clipR < r) clipR = r;

        sf::Vector2f quad[4] = {
            {src.worldPos.x - clipR, src.worldPos.y - clipR},
            {src.worldPos.x + clipR, src.worldPos.y - clipR},
            {src.worldPos.x - clipR, src.worldPos.y + clipR},
            {src.worldPos.x + clipR, src.worldPos.y + clipR}
        };

        sf::VertexArray va(sf::PrimitiveType::TriangleStrip, 4);
        for (int i = 0; i < 4; ++i) {
            va[i].position  = quad[i];
            va[i].texCoords = quad[i];
            va[i].color     = sf::Color::White;
        }

        m_shader.setUniform("center",     src.worldPos);
        m_shader.setUniform("clipRadius", clipR);
        m_shader.setUniform("glowSigma",  gSigma);
        m_shader.setUniform("edgeColor",
            sf::Glsl::Vec4{src.tint.r / 255.f, src.tint.g / 255.f,
                           src.tint.b / 255.f, src.tint.a / 255.f});

        sf::RenderStates states;
        states.shader    = &m_shader;
        states.blendMode = sf::BlendAdd;
        target.draw(va, states);
    }
}

// ============================================================
// drawBatched — 世界坐标 RT (viewport 重置, 与其他 shader 一致)
// ============================================================
void BloomRenderer::drawBatched(sf::RenderTarget& target) {
    if (m_batched.empty() && m_trails.empty()) return;

    // ---- lazy-init RT & blur shader ----
    if (!m_batchInited) {
        sf::Vector2u sz = target.getSize();
        float viewAR = target.getView().getSize().x / target.getView().getSize().y;
        unsigned int hh = sz.y / 2;
        unsigned int hw = static_cast<unsigned int>(static_cast<float>(hh) * viewAR);
        (void)m_batchTex.resize({hw, hh});
        m_batchTex.setSmooth(true);

        if (!m_batchBlurShader.loadFromFile("assets/batch_blur.frag",
                                             sf::Shader::Type::Fragment))
            printf("[WARN] batch_blur.frag shader load failed\n");
        m_batchInited = true;
    }

    sf::Vector2u bSize = m_batchTex.getSize();
    sf::Vector2f vs = target.getView().getSize();
    sf::Vector2f vc = target.getView().getCenter();

    float viewZoom = computeViewZoom(target);
    float zoomScale = std::pow(viewZoom, zoomPower);
    float spotR = std::max(batchRadius * zoomScale, 2.f);

    // ---- Pass 1: 世界坐标画入 RT (viewport 重置→全 RT) ----
    sf::View rtView = target.getView();
    rtView.setViewport(sf::FloatRect({0.f, 0.f}, {1.f, 1.f}));
    m_batchTex.setView(rtView);
    m_batchTex.clear(sf::Color::Transparent);

    // 1a: 光点
    if (!m_batched.empty()) {
        sf::VertexArray spots(sf::PrimitiveType::Triangles);
        spots.resize(m_batched.size() * 6);

        for (size_t i = 0; i < m_batched.size(); ++i) {
            float cx = m_batched[i].worldPos.x, cy = m_batched[i].worldPos.y;
            float b  = m_batched[i].brightness * glowBrightness;
            uint8_t a = static_cast<uint8_t>(std::clamp(b * 255.f, 0.f, 255.f));
            sf::Color c = m_batched[i].color; c.a = a;

            float l = cx - spotR, r = cx + spotR;
            float t = cy - spotR, b2 = cy + spotR;
            size_t vi = i * 6;
            spots[vi+0].position = {l, t};  spots[vi+0].color = c;
            spots[vi+1].position = {r, t};  spots[vi+1].color = c;
            spots[vi+2].position = {l, b2}; spots[vi+2].color = c;
            spots[vi+3].position = {r, t};  spots[vi+3].color = c;
            spots[vi+4].position = {r, b2}; spots[vi+4].color = c;
            spots[vi+5].position = {l, b2}; spots[vi+5].color = c;
        }

        sf::RenderStates st;
        st.blendMode = sf::BlendAdd;
        m_batchTex.draw(spots, st);
    }

    // 1b: 拖尾线
    if (!m_trails.empty()) {
        sf::VertexArray trails(sf::PrimitiveType::Triangles);
        trails.resize(m_trails.size() * 6);

        for (size_t i = 0; i < m_trails.size(); ++i) {
            float x0 = m_trails[i].from.x, y0 = m_trails[i].from.y;
            float x1 = m_trails[i].to.x,   y1 = m_trails[i].to.y;
            float dx = x1 - x0, dy = y1 - y0;
            float len = std::hypot(dx, dy);
            if (len < 0.5f) { x1 = x0 + 0.5f; y1 = y0; len = 0.5f; dx = 0.5f; dy = 0.f; }
            // ★ per-trail 半宽: 各弹种/弹射物自带宽度 × 缩放, 取代全局 spotR
            float halfW = std::max(std::sqrt(m_trails[i].width) * zoomScale * 20.f, 0.5f*zoomScale);
            float nx = -dy / len * halfW;
            float ny =  dx / len * halfW;

            float b  = m_trails[i].brightness * glowBrightness;
            uint8_t a = static_cast<uint8_t>(std::clamp(b * 255.f, 0.f, 255.f));
            sf::Color c = m_trails[i].color; c.a = a;

            size_t vi = i * 6;
            trails[vi+0].position = {x0 - nx, y0 - ny}; trails[vi+0].color = c;
            trails[vi+1].position = {x0 + nx, y0 + ny}; trails[vi+1].color = c;
            trails[vi+2].position = {x1 - nx, y1 - ny}; trails[vi+2].color = c;
            trails[vi+3].position = {x0 + nx, y0 + ny}; trails[vi+3].color = c;
            trails[vi+4].position = {x1 + nx, y1 + ny}; trails[vi+4].color = c;
            trails[vi+5].position = {x1 - nx, y1 - ny}; trails[vi+5].color = c;
        }

        sf::RenderStates st;
        st.blendMode = sf::BlendAdd;
        m_batchTex.draw(trails, st);
    }

    m_batchTex.display();

    // ---- Pass 2: 模糊 + 世界坐标 sprite 合成 ----
    m_batchBlurShader.setUniform("texture", m_batchTex.getTexture());
    m_batchBlurShader.setUniform("texSize",
        sf::Vector2f(1.f / bSize.x, 1.f / bSize.y));
    float invSigma2 = 1.f / (batchBlurPx * batchBlurPx);
    m_batchBlurShader.setUniform("invSigma2", invSigma2);

    sf::Sprite sprite(m_batchTex.getTexture());
    sprite.setPosition(vc - vs * 0.5f);
    sprite.setScale({vs.x / bSize.x, vs.y / bSize.y});

    sf::RenderStates blurStates;
    blurStates.shader    = &m_batchBlurShader;
    blurStates.blendMode = sf::BlendAdd;
    target.draw(sprite, blurStates);
}
