#include "SimpleExhaustRenderer.h"
#include "core/Constants.h"   // Const::PI
#include <cmath>
#include <algorithm>
#include <cstdint>

void SimpleExhaustRenderer::submit(const SimpleExhaustState& s) {
    if (s.active && s.opacity > 0.001f && s.length > 0.1f)
        m_exhausts.push_back(s);
}

void SimpleExhaustRenderer::clear() {
    m_exhausts.clear();
}

// ============================================================
// init — 懒初始化 RT + blur shader（参考 BloomRenderer）
// ============================================================

void SimpleExhaustRenderer::init(const sf::RenderTarget& target) {
    if (m_inited) return;

    sf::Vector2u sz = target.getSize();
    float viewAR = target.getView().getSize().x / target.getView().getSize().y;
    unsigned int hh = sz.y / 2;
    unsigned int hw = static_cast<unsigned int>(static_cast<float>(hh) * viewAR);
    if (hw < 1) hw = 1;
    (void)m_rt.resize({hw, hh});
    m_rt.setSmooth(true);

    if (!m_blurShader.loadFromFile("assets/batch_blur.frag",
                                     sf::Shader::Type::Fragment))
        printf("[WARN] batch_blur.frag load failed for SimpleExhaust\n");

    m_inited = true;
}

// ============================================================
// drawBatch — RT 绘制 → blur → 合成
// ============================================================

void SimpleExhaustRenderer::drawBatch(sf::RenderTarget& target) {
    if (m_exhausts.empty()) return;

    init(target);

    sf::Vector2u bSize = m_rt.getSize();
    if (bSize.x == 0 || bSize.y == 0) return;

    sf::Vector2f vs = target.getView().getSize();
    sf::Vector2f vc = target.getView().getCenter();

    // ---- Pass 1: 世界坐标画入 RT ----
    sf::View rtView = target.getView();
    rtView.setViewport(sf::FloatRect({0.f, 0.f}, {1.f, 1.f}));
    m_rt.setView(rtView);
    m_rt.clear(sf::Color::Transparent);

    sf::VertexArray tris(sf::PrimitiveType::Triangles);
    tris.resize(m_exhausts.size() * 6);

    for (size_t i = 0; i < m_exhausts.size(); ++i) {
        const auto& s = m_exhausts[i];

        sf::Vector2f dir = s.direction;
        float len2 = dir.x * dir.x + dir.y * dir.y;
        if (len2 < 0.0001f) { dir = {0.f, -1.f}; }
        else dir = dir / std::sqrt(len2);
        sf::Vector2f perp(-dir.y, dir.x);

        float halfRad = s.halfAngleDeg * Const::PI / 180.f;
        // 近端半宽 (梯形短边/2)：默认 1.5 保持导弹尾焰逐字不变；
        // 敌舰由喷管宽度给定 (见 ShipEnemy::submitExhaust)
        float nearHalf = (s.nearHalf > 0.01f) ? s.nearHalf : 1.5f;
        float farHalf  = nearHalf + s.length * std::tan(halfRad);

        sf::Vector2f nPos = s.nozzlePos;
        sf::Vector2f tip  = nPos + dir * s.length;

        uint8_t ao = static_cast<uint8_t>(std::clamp(s.opacity * 255.f, 0.f, 255.f));
        sf::Color col0 = s.color; col0.a = ao;
        sf::Color col1 = s.color; col1.a = 0;

        sf::Vector2f nearL = nPos - perp * nearHalf;
        sf::Vector2f nearR = nPos + perp * nearHalf;
        sf::Vector2f farL  = tip  - perp * farHalf;
        sf::Vector2f farR  = tip  + perp * farHalf;

        size_t vi = i * 6;
        tris[vi+0].position = nearL; tris[vi+0].color = col0;
        tris[vi+1].position = nearR; tris[vi+1].color = col0;
        tris[vi+2].position = farR;  tris[vi+2].color = col1;
        tris[vi+3].position = nearL; tris[vi+3].color = col0;
        tris[vi+4].position = farR;  tris[vi+4].color = col1;
        tris[vi+5].position = farL;  tris[vi+5].color = col1;
    }

    sf::RenderStates st;
    st.blendMode = sf::BlendAdd;
    m_rt.draw(tris, st);
    m_rt.display();

    // ---- Pass 2+3: 模糊 + 合成 ----
    m_blurShader.setUniform("texture", m_rt.getTexture());
    m_blurShader.setUniform("texSize",
        sf::Vector2f(1.f / bSize.x, 1.f / bSize.y));
    // ★ shader 声明的 uniform 是 invSigma2（CPU 预计算 1/σ²）。
    //   原代码设置 "sigma" 不存在于 shader：每帧触发 SFML 错误日志，
    //   且 invSigma2 保持 0 → 权重全 1 → 模糊退化为方盒。
    m_blurShader.setUniform("invSigma2", 1.f / (blurSigma * blurSigma));

    sf::Sprite sprite(m_rt.getTexture());
    sprite.setPosition(vc - vs * 0.5f);
    sprite.setScale({vs.x / bSize.x, vs.y / bSize.y});

    // ★ 合成必须【直接相加 RT 的 rgb】，不能再乘一次 sprite 的 alpha。
    //   Pass 1 用的是 sf::BlendAdd = (SrcAlpha, One)，已把 RT 写成预乘形式
    //   (rgb = 顶点色·α, a = α)；若此处再用 BlendAdd，最终亮度 = 顶点色·α²
    //   —— alpha=64 只剩 ~16/255 ≈ 6%，尾焰会近乎不可见（这也正是"看不见敌人尾焰"的原因）。
    //   改用 One/One 相加后，屏幕增量 = 顶点色·α，与「四顶点 alpha」语义一致。
    const sf::BlendMode premulAdd(sf::BlendMode::Factor::One,
                                  sf::BlendMode::Factor::One,
                                  sf::BlendMode::Equation::Add,
                                  sf::BlendMode::Factor::One,
                                  sf::BlendMode::Factor::One,
                                  sf::BlendMode::Equation::Add);
    sf::RenderStates blurStates;
    blurStates.shader    = &m_blurShader;
    blurStates.blendMode = premulAdd;
    target.draw(sprite, blurStates);
}
