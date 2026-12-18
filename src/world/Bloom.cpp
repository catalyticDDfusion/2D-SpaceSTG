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

void BloomRenderer::add(const BloomSource& src) {
    if (src.brightness > 0.001f && src.radius > 0.f)
        m_sources.push_back(src);
}

void BloomRenderer::addBatchedRibbon(const sf::Vector2f (&pts)[2],
                                     const std::uint8_t (&alpha)[2],
                                     sf::Color color, float width) {
    if (alpha[0] == 0) return;
    BatchedRibbon r;
    r.pts[0] = pts[0]; r.pts[1] = pts[1];
    r.alpha[0] = alpha[0]; r.alpha[1] = alpha[1];
    r.color = color;
    r.width = width;
    m_ribbons.push_back(r);
}

void BloomRenderer::clear() {
    m_sources.clear();
    m_ribbons.clear();
}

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

void BloomRenderer::drawBatched(sf::RenderTarget& target) {
    if (m_ribbons.empty()) return;

    // 直接几何绘制：中心亮、边缘透明 + 1px 亮芯，不再经半分辨率 RT 和高斯模糊。
    const float zoomScale = std::pow(computeViewZoom(target), zoomPower);
    const std::size_t n = m_ribbons.size();
    m_ribbonVerts.resize(n * 12);
    m_ribbonCoreVerts.resize(n * 2);

    std::size_t vi = 0;
    std::size_t ci = 0;
    for (const auto& rib : m_ribbons) {
        const float halfW = std::max(std::sqrt(rib.width) * zoomScale * 10.f,
                                     0.5f * zoomScale);
        const sf::Vector2f a = rib.pts[0];
        sf::Vector2f b = rib.pts[1];
        float dx = b.x - a.x, dy = b.y - a.y;
        float len = std::sqrt(dx * dx + dy * dy);
        if (len < 0.5f) { b = {a.x + 0.5f, a.y}; dx = 0.5f; dy = 0.f; len = 0.5f; }
        const float nx = -dy / len * halfW;
        const float ny =  dx / len * halfW;

        sf::Color cA = rib.color; cA.a = rib.alpha[0];
        sf::Color cB = rib.color; cB.a = rib.alpha[1];
        sf::Color eA = rib.color; eA.a = 0;
        sf::Color eB = rib.color; eB.a = 0;

        const sf::Vector2f hL{a.x - nx, a.y - ny};
        const sf::Vector2f hR{a.x + nx, a.y + ny};
        const sf::Vector2f tL{b.x - nx, b.y - ny};
        const sf::Vector2f tR{b.x + nx, b.y + ny};
        const sf::Vertex hCen{a, cA};
        const sf::Vertex tCen{b, cB};
        const sf::Vertex hLeft{hL, eA}, hRight{hR, eA};
        const sf::Vertex tLeft{tL, eB}, tRight{tR, eB};

        m_ribbonVerts[vi++] = hLeft;  m_ribbonVerts[vi++] = hCen; m_ribbonVerts[vi++] = tCen;
        m_ribbonVerts[vi++] = hLeft;  m_ribbonVerts[vi++] = tCen; m_ribbonVerts[vi++] = tLeft;
        m_ribbonVerts[vi++] = hCen;   m_ribbonVerts[vi++] = hRight; m_ribbonVerts[vi++] = tRight;
        m_ribbonVerts[vi++] = hCen;   m_ribbonVerts[vi++] = tRight; m_ribbonVerts[vi++] = tCen;

        m_ribbonCoreVerts[ci++] = hCen;
        m_ribbonCoreVerts[ci++] = tCen;
    }

    sf::RenderStates states;
    states.blendMode = sf::BlendAdd;
    target.draw(m_ribbonVerts, states);
    target.draw(m_ribbonCoreVerts, states);
}
