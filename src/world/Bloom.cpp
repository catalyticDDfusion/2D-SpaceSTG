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

void BloomRenderer::addBatchedRibbon(const sf::Vector2f (&pts)[5],
                                     const std::uint8_t (&alpha)[5],
                                     sf::Color color, float width) {
    BatchedRibbon r;
    for (int i = 0; i < 5; ++i) { r.pts[i] = pts[i]; r.alpha[i] = alpha[i]; }
    r.color = color;
    r.width = width;
    // 整条已全透明 → 跳过
    if (r.alpha[0] == 0) return;
    m_ribbons.push_back(r);
}

void BloomRenderer::clear() {
    m_sources.clear();
    m_batched.clear();
    m_trails.clear();
    m_ribbons.clear();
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
    if (m_batched.empty() && m_trails.empty() && m_ribbons.empty()) return;

    // ---- lazy-init RT & blur shader ----
    if (!m_batchInited) {
        sf::Vector2u sz = target.getSize();
        float viewAR = target.getView().getSize().x / target.getView().getSize().y;
        unsigned int hh = sz.y / 2;
        unsigned int hw = static_cast<unsigned int>(static_cast<float>(hh) * viewAR);
        (void)m_batchTex.resize({hw, hh});
        m_batchTex.setSmooth(true);
        (void)m_blurTex.resize({hw, hh});
        m_blurTex.setSmooth(true);

        // 方向性可分离高斯（水平/垂直趟由 direction uniform 切换），R=6。
        // 归一化保留能量 → 不会像旧 Cauchy 那样平均变淡；sigma 在 RT 像素里。
        // ★ 权重 weights[i] = exp(-i²/2σ²) 由 CPU 预计算后按数组传入（[0]=中心点）。
        //   原实现在片元循环内逐轮调用 exp()，全窗口趟约 1150 万次/帧；σ 是常量，
        //   提到 per-draw 后片元侧只剩查表与乘法，数学结果逐位不变。
        static const char* gaussFrag =
            "uniform sampler2D texture;\n"
            "uniform vec2  direction;\n"    // (1/宽,0) 或 (0,1/高)
            "uniform float weights[7];\n"   // [0]=中心, [i]=第 i 对邻点
            "uniform float gain;\n"
            "const int R = 6;\n"
            "void main(){\n"
            "  vec2 uv = gl_TexCoord[0].st;\n"
            "  vec4 c = texture2D(texture, uv) * weights[0];\n"
            "  float total = weights[0];\n"
            "  for(int i=1;i<=R;i++){\n"
            "    vec2 o = float(i)*direction;\n"
            "    c += (texture2D(texture, uv+o) + texture2D(texture, uv-o)) * weights[i];\n"
            "    total += 2.0*weights[i];\n"
            "  }\n"
            "  gl_FragColor = c / total * gain;\n"
            "}\n";
        if (!m_batchBlurShader.loadFromMemory(gaussFrag, sf::Shader::Type::Fragment))
            printf("[WARN] gaussian blur shader load failed\n");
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

    // 1c: 渐变曳光条带（历史多点，段内线性 alpha）
    if (!m_ribbons.empty()) {
        sf::VertexArray ribbons(sf::PrimitiveType::Triangles);
        ribbons.resize(m_ribbons.size() * 4 * 6);  // 每根 4 段
        size_t vi = 0;
        for (const auto& rib : m_ribbons) {
            float halfW = std::max(std::sqrt(rib.width) * zoomScale * 20.f, 0.5f * zoomScale);
            for (int s = 0; s < 4; ++s) {
                sf::Vector2f a = rib.pts[s], b = rib.pts[s + 1];
                float dx = b.x - a.x, dy = b.y - a.y;
                float len = std::hypot(dx, dy);
                if (len < 0.5f) { b = {a.x + 0.5f, a.y}; dx = 0.5f; dy = 0.f; len = 0.5f; }
                float nx = -dy / len * halfW;
                float ny =  dx / len * halfW;

                sf::Color cA = rib.color; cA.a = rib.alpha[s];
                sf::Color cB = rib.color; cB.a = rib.alpha[s + 1];

                ribbons[vi+0].position = {a.x - nx, a.y - ny}; ribbons[vi+0].color = cA;
                ribbons[vi+1].position = {a.x + nx, a.y + ny}; ribbons[vi+1].color = cA;
                ribbons[vi+2].position = {b.x - nx, b.y - ny}; ribbons[vi+2].color = cB;
                ribbons[vi+3].position = {a.x + nx, a.y + ny}; ribbons[vi+3].color = cA;
                ribbons[vi+4].position = {b.x + nx, b.y + ny}; ribbons[vi+4].color = cB;
                ribbons[vi+5].position = {b.x - nx, b.y - ny}; ribbons[vi+5].color = cB;
                vi += 6;
            }
        }

        sf::RenderStates st;
        st.blendMode = sf::BlendAdd;
        m_batchTex.draw(ribbons, st);
    }

    m_batchTex.display();

    // ---- Pass 2: 可分离高斯模糊 (水平 → 垂直)，两趟都留在 RT 分辨率 ----
    //   ★ 垂直趟原本是"先放大到窗口再模糊"，在 1600×1200 全窗口跑 13 tap（约 2500 万次
    //     取样/帧）。现在两趟都在 800×600 上做，最后只做一次双线性放大合成（无 shader、
    //     1 次采样）。重的那趟 2500 万 → 190 万取样，且片元侧不再有 exp()。
    //   代价: 模糊在放大前发生，垂直方向的等效模糊半径相对旧实现变大（见 batchGaussSigma）。
    float gaussW[7];
    {
        const float twoSigma2 = 2.f * batchGaussSigma * batchGaussSigma;
        gaussW[0] = 1.f;                       // 中心点权重
        for (int i = 1; i <= 6; ++i)
            gaussW[i] = std::exp(-static_cast<float>(i * i) / twoSigma2);
    }

    sf::View fullView(sf::FloatRect({0.f, 0.f}, {float(bSize.x), float(bSize.y)}));

    //   水平趟: m_batchTex -> m_blurTex (identity view, 1:1)
    m_blurTex.setView(fullView);
    m_blurTex.clear(sf::Color::Transparent);

    m_batchBlurShader.setUniform("texture", m_batchTex.getTexture());
    m_batchBlurShader.setUniform("direction", sf::Vector2f(1.f / bSize.x, 0.f));
    m_batchBlurShader.setUniformArray("weights", gaussW, 7);
    m_batchBlurShader.setUniform("gain", 1.f);

    sf::Sprite hSprite(m_batchTex.getTexture());
    hSprite.setPosition({0.f, 0.f});
    sf::RenderStates hStates;
    hStates.shader = &m_batchBlurShader;
    // ★ 全屏 pass = 覆盖整个 RT → 用 BlendNone 直接覆写。
    //   默认 BlendAlpha 会把源色再乘一次源 alpha，而 RT 里存的已是预乘数据
    //   (rgb = 顶点色·α)，于是细线的 rgb 被多乘一遍 α → 模糊后亮度塌成 α²。
    hStates.blendMode = sf::BlendNone;
    m_blurTex.draw(hSprite, hStates);
    m_blurTex.display();

    //   垂直趟: m_blurTex -> m_batchTex (ping-pong; Pass 1 的几何此时已不需要)
    m_batchTex.setView(fullView);
    m_batchTex.clear(sf::Color::Transparent);

    m_batchBlurShader.setUniform("texture", m_blurTex.getTexture());
    m_batchBlurShader.setUniform("direction", sf::Vector2f(0.f, 1.f / bSize.y));
    m_batchBlurShader.setUniformArray("weights", gaussW, 7);
    m_batchBlurShader.setUniform("gain", batchBlurGain);

    sf::Sprite vSprite(m_blurTex.getTexture());
    vSprite.setPosition({0.f, 0.f});
    sf::RenderStates vStates;
    vStates.shader = &m_batchBlurShader;
    vStates.blendMode = sf::BlendNone;   // 同上：全屏覆写，不得再乘 α
    m_batchTex.draw(vSprite, vStates);
    m_batchTex.display();

    // ---- 合成: 模糊图双线性放大上屏 (additive) ----
    //   gain 已在垂直趟内乘入，故此处只是一次采样 + 放大，不需要 shader。
    sf::Sprite sprite(m_batchTex.getTexture());
    sprite.setPosition(vc - vs * 0.5f);
    sprite.setScale({vs.x / bSize.x, vs.y / bSize.y});

    // ★ 合成直接相加 RT 的 rgb：RT 已是预乘 (rgb = 顶点色·α)，
    //   若用 sf::BlendAdd (SrcAlpha, One) 会再乘一次 α → 屏幕增量 = 顶点色·α²，
    //   细/暗源（子弹曳光、碎片）被压得很暗。One/One 相加后增量 = 顶点色·α，
    //   亮度与线宽、缩放无关（细条不再因模糊掉亮）。
    const sf::BlendMode premulAdd(sf::BlendMode::Factor::One,
                                  sf::BlendMode::Factor::One,
                                  sf::BlendMode::Equation::Add,
                                  sf::BlendMode::Factor::One,
                                  sf::BlendMode::Factor::One,
                                  sf::BlendMode::Equation::Add);
    sf::RenderStates blurStates;
    blurStates.blendMode = premulAdd;
    target.draw(sprite, blurStates);
}
