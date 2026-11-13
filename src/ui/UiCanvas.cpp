#include "UiCanvas.h"
#include <cstdio>

namespace {

// 预乘 alpha 的 over 合成：源已由 shader 输出 = 颜色×alpha + 泛光。
const sf::BlendMode kPremulOver(
    sf::BlendMode::Factor::One,
    sf::BlendMode::Factor::OneMinusSrcAlpha,
    sf::BlendMode::Equation::Add,
    sf::BlendMode::Factor::One,
    sf::BlendMode::Factor::OneMinusSrcAlpha,
    sf::BlendMode::Equation::Add);

} // namespace

void UiCanvas::captureScene(sf::RenderWindow& window) {
    const sf::Vector2u size = window.getSize();
    if (size.x == 0u || size.y == 0u) return;

    if (m_scene.getSize() != size) {
        if (!m_scene.resize(size)) {
            // 抓取失败：给 shader 一张 1×1 黑纹理，补色退化为“白线”。
            (void)m_scene.resize({1u, 1u});
            const std::uint8_t black[4] = {0u, 0u, 0u, 255u};
            m_scene.update(black);
            return;
        }
    }
    m_scene.update(window);
}

bool UiCanvas::begin(sf::RenderWindow& window) {
    const sf::Vector2u size = window.getSize();
    if (size.x == 0u || size.y == 0u) return false;

    if (m_size != size || m_ui.getSize() != size) {
        if (!m_ui.resize(size)) return false;
        m_size = size;
    }

    m_ui.setView(window.getView());
    m_ui.clear(sf::Color::Transparent);
    return true;
}

sf::RenderTarget& UiCanvas::target() {
    return m_ui;
}

bool UiCanvas::loadShader() {
    if (m_shaderTried) return m_shaderReady;
    m_shaderTried = true;

    m_shaderReady = m_shader.loadFromFile("assets/ui_composite.frag",
                                          sf::Shader::Type::Fragment);
    if (!m_shaderReady)
        std::printf("[WARN] ui_composite.frag shader load failed\n");
    return m_shaderReady;
}

void UiCanvas::composite(sf::RenderWindow& window) {
    if (m_size.x == 0u || m_size.y == 0u) return;
    m_ui.display();

    m_savedView = window.getView();
    const sf::Vector2f size(static_cast<float>(m_size.x), static_cast<float>(m_size.y));
    window.setView(sf::View(sf::FloatRect({0.f, 0.f}, size)));

    if (!loadShader()) {
        // 退路：无补色/无泛光，至少把线框贴回屏幕。
        sf::Sprite sprite(m_ui.getTexture());
        sf::RenderStates states;
        states.blendMode = kPremulOver;
        window.draw(sprite, states);
        window.setView(m_savedView);
        return;
    }

    m_shader.setUniform("uiTexture", m_ui.getTexture());
    m_shader.setUniform("sceneTexture", m_scene);
    m_shader.setUniform("texel", sf::Vector2f(1.f / size.x, 1.f / size.y));
    m_shader.setUniform("bloomRadius", UiCanvasStyle::BLOOM_RADIUS_PX);
    m_shader.setUniform("bloomStrength", UiCanvasStyle::BLOOM_STRENGTH);
    m_shader.setUniform("complement", UiCanvasStyle::COMPLEMENT);
    m_shader.setUniform("sceneFlipY", UiCanvasStyle::SCENE_FLIP_Y);

    // 纹理是 GL 底左原点，屏幕坐标是左上原点：texCoord.y 取反。
    m_quad[0] = sf::Vertex{{0.f, 0.f},      sf::Color::White, {0.f, 1.f}};
    m_quad[1] = sf::Vertex{{size.x, 0.f},   sf::Color::White, {1.f, 1.f}};
    m_quad[2] = sf::Vertex{{0.f, size.y},   sf::Color::White, {0.f, 0.f}};
    m_quad[3] = sf::Vertex{{size.x, size.y},sf::Color::White, {1.f, 0.f}};

    sf::RenderStates states;
    states.shader = &m_shader;
    states.blendMode = kPremulOver;
    window.draw(m_quad, states);

    window.setView(m_savedView);
}
