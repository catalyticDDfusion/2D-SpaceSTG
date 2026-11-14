#include "Camera.h"
#include "../core/GameSettings.h"
#include <cmath>

// ============================================================
// 编译开关：鼠标 look-ahead 阻尼相机
// ============================================================
#define ENABLE_MOUSE_CAMERA_LOOKAHEAD

namespace {

#ifdef ENABLE_MOUSE_CAMERA_LOOKAHEAD
constexpr float CAM_DAMP_TAU = 0.18f;  // 阻尼时间常数（秒，越大越慢）
#endif

// 缩放限幅（滚轮累计后的夹取范围）
constexpr float CAM_ZOOM_MIN = 0.02f;
constexpr float CAM_ZOOM_MAX = 80.0f;

}  // namespace

Camera::Camera() {
    m_uiView.setViewport(sf::FloatRect({0.f, 0.f}, {1.f, 1.f}));
}

void Camera::toggleLookAhead() {
    const GameSettings& gs = GameSettings::getInstance();
    m_lookOverride = !m_lookOverride.value_or(gs.cameraLookAheadEnabled());
}

void Camera::update(sf::Vector2f targetPos, float dt,
                    sf::Vector2u windowSize, sf::Vector2i mousePixel) {
    const sf::Vector2f win(static_cast<float>(windowSize.x),
                           static_cast<float>(windowSize.y));
    const sf::Vector2f viewSize = win * m_zoom;

#ifdef ENABLE_MOUSE_CAMERA_LOOKAHEAD
    // 鼠标屏幕偏移归一化到 [-0.5, 0.5]（屏幕中心 = 0 → 相机锁玩家）
    const sf::Vector2f mouseF(static_cast<float>(mousePixel.x),
                              static_cast<float>(mousePixel.y));
    const sf::Vector2f norm((mouseF.x - win.x * 0.5f) / win.x,
                            (mouseF.y - win.y * 0.5f) / win.y);

    const GameSettings& gs = GameSettings::getInstance();
    const bool lookOn = m_lookOverride.value_or(gs.cameraLookAheadEnabled());
    const float lookAhead = lookOn ? gs.cameraLookAheadStrength() : 0.f;

    // ★ 只阻尼【偏移量】，绝不阻尼船体位置。
    const sf::Vector2f offsetTarget(norm.x * viewSize.x * lookAhead,
                                    norm.y * viewSize.y * lookAhead);
    const float k = 1.f - std::exp(-dt / CAM_DAMP_TAU);
    m_offset += (offsetTarget - m_offset) * k;
#endif

    // 世界视图尺寸 = 窗口像素 × zoom（视野随窗口变大）
    m_worldView.setSize(viewSize);
    syncUiView(windowSize);
    m_worldView.setCenter(targetPos + m_offset);
}

void Camera::onWindowResized(sf::Vector2u windowSize) {
    const sf::Vector2f win(static_cast<float>(windowSize.x),
                           static_cast<float>(windowSize.y));
    m_worldView.setSize(win * m_zoom);
    syncUiView(windowSize);
}

void Camera::syncUiView(sf::Vector2u windowSize) {
    const sf::Vector2f win(static_cast<float>(windowSize.x),
                           static_cast<float>(windowSize.y));
    m_uiView.setSize(win);
    m_uiView.setCenter(win * 0.5f);
}

// ── 滚轮缩放 ──
// ★ 只改 zoom，不动视图尺寸：尺寸在下一帧 update / 本帧 onWindowResized 生效。
void Camera::zoomBy(float factor) {
    m_zoom *= factor;
    if (m_zoom < CAM_ZOOM_MIN) m_zoom = CAM_ZOOM_MIN;
    if (m_zoom > CAM_ZOOM_MAX) m_zoom = CAM_ZOOM_MAX;
}

void Camera::reset(sf::Vector2f targetPos) {
    m_zoom   = 1.0f;
    m_offset = sf::Vector2f(0.f, 0.f);
    m_worldView.setCenter(targetPos);
}
