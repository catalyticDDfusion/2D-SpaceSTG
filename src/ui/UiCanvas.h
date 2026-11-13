#pragma once
#include <SFML/Graphics.hpp>

// ============================================================
// UiCanvas — 战斗 HUD 的独立透明画布 + 自动灰度补色 + 泛光
// ============================================================
// 用法（PlayingRenderer::drawOverlay）：
//   1) captureScene(window)  在 HUD 之前把世界层抓成纹理（只用于读背景亮度）
//   2) begin(window)         建/清透明 UI 画布，view 与窗口当前 view 一致
//   3) 所有 HUD 绘制到 target()
//   4) composite(window)     一个全屏 shader：按背景亮度做灰度互补 + 泛光，
//                            以预乘 alpha 叠加回世界（不覆盖世界层）
//
// ★ 补色不是“全彩反相”：只按背景灰度算出一个黑/白目标，把 UI 像素的
//   亮度推向它；彩色线（警示红）会保留一部分色相，靠 complement 系数调。
// ★ 泛光半径/强度/补色强度都在下面集中给出，是风格旋钮。
//
// ★ 文字目前仍是 sf::Text（msyh.ttc 光栅化字形），但它已经和线框一起进
//   同一张画布、同一套补色/泛光；将来换成特殊 TTF / 笔画字体时，只需替换
//   TextRender 的字形来源，本类的画布/合成接口不变。
namespace UiCanvasStyle {
constexpr float BLOOM_RADIUS_PX = 7.f;    // 泛光采样半径（屏幕像素）
constexpr float BLOOM_STRENGTH  = 0.55f;  // 泛光叠加强度
constexpr float COMPLEMENT      = 0.85f;  // 灰度互补强度：0 = 原色，1 = 完全按背景反相
constexpr float SCENE_FLIP_Y    = 0.f;    // 背景纹理上下翻转；实测反了改成 1
} // namespace UiCanvasStyle

class UiCanvas {
public:
    // 世界层绘制完之后调用；抓一份背景供补色 shader 采样。
    void captureScene(sf::RenderWindow& window);

    // 建/清透明 UI 画布；失败返回 false（调用方应退回直接绘制）。
    bool begin(sf::RenderWindow& window);

    sf::RenderTarget& target();

    // 显示 UI 画布，执行补色 + 泛光合成；恢复调用前的窗口 view。
    void composite(sf::RenderWindow& window);

private:
    bool loadShader();

    sf::RenderTexture m_ui;
    sf::Texture       m_scene;
    sf::Shader        m_shader;
    bool              m_shaderReady = false;
    bool              m_shaderTried = false;

    sf::VertexArray m_quad{sf::PrimitiveType::TriangleStrip, 4};
    sf::View        m_savedView;
    sf::Vector2u    m_size{0u, 0u};
};
