#include "Camera.h"
#include "../core/GameSettings.h"
#include <cmath>

// ============================================================
// 编译开关：鼠标 look-ahead 阻尼相机
// ============================================================
// ★ 当前：已启用；实际是否生效与强度由设置页（GameSettings）运行时控制。
//   注释掉下面一行即回到硬跟随（相机手感尚未定稿，保留开关便于随时对比）。
//   注：MainMenuPage 用的是同一套局部 #define 风格，不过那边没有阻尼。
#define ENABLE_MOUSE_CAMERA_LOOKAHEAD

namespace {

#ifdef ENABLE_MOUSE_CAMERA_LOOKAHEAD
// 相机阻尼时间常数（look-ahead 强度改由 GameSettings 运行时配置）
constexpr float CAM_DAMP_TAU = 0.18f;  // 阻尼时间常数（秒，越大越慢）
#endif

// 缩放限幅（滚轮累计后的夹取范围）
constexpr float CAM_ZOOM_MIN = 0.05f;
constexpr float CAM_ZOOM_MAX = 20.0f;

}  // namespace

Camera::Camera() {
    // UI 视图固定全窗 viewport（UI 坐标 = 窗口像素，固定大小不缩放）
    m_uiView.setViewport(sf::FloatRect({0.f, 0.f}, {1.f, 1.f}));
}

// ── CapsLock：运行时切换 look-ahead（只覆盖本次运行，不读写 GameSettings）──
void Camera::toggleLookAhead() {
    const GameSettings& gs = GameSettings::getInstance();
    m_lookOverride = !m_lookOverride.value_or(gs.cameraLookAheadEnabled());
}

// ── 每帧一次：推进 look-ahead 偏移 → 对准 ──
void Camera::update(sf::Vector2f targetPos, float dt,
                    sf::Vector2u windowSize, sf::Vector2i mousePixel) {
    const sf::Vector2f win(static_cast<float>(windowSize.x),
                           static_cast<float>(windowSize.y));
    const sf::Vector2f viewSize = win * m_zoom;

#ifdef ENABLE_MOUSE_CAMERA_LOOKAHEAD
    // 鼠标屏幕偏移归一化到 [-0.5, 0.5]（屏幕中心 = 0 → 相机锁玩家）
    // 注：SFML 3 的 Vector2f 不支持逐分量乘除，这里手动展开
    const sf::Vector2f mouseF(static_cast<float>(mousePixel.x),
                              static_cast<float>(mousePixel.y));
    const sf::Vector2f norm((mouseF.x - win.x * 0.5f) / win.x,
                            (mouseF.y - win.y * 0.5f) / win.y);

    // 强度从设置读（关闭时 = 0 → 相机硬跟随玩家）；CapsLock 的运行时覆盖优先
    const GameSettings& gs = GameSettings::getInstance();
    const bool lookOn = m_lookOverride.value_or(gs.cameraLookAheadEnabled());
    const float lookAhead = lookOn ? gs.cameraLookAheadStrength() : 0.f;

    // ★ 只阻尼【偏移量】，绝不阻尼船体位置。
    //   曾把阻尼加在绝对中心上（中心 ← 阻尼趋近 targetPos + 偏移）：一阶滞后的
    //   稳态误差 = v·CAM_DAMP_TAU，且方向恰好是速度方向 → 表现为“舰船朝世界速度
    //   方向漂移 / 相机对不准准星”。偏移量阻尼没有这个副作用（怎么动都是局部平滑）。
    const sf::Vector2f offsetTarget(norm.x * viewSize.x * lookAhead,
                                    norm.y * viewSize.y * lookAhead);
    const float k = 1.f - std::exp(-dt / CAM_DAMP_TAU);   // 指数阻尼
    m_offset += (offsetTarget - m_offset) * k;
#endif

    // 世界视图尺寸 = 窗口像素 × zoom（视野随窗口变大）
    m_worldView.setSize(viewSize);
    // UI 视图显式对齐窗口像素（不随 zoom 缩放）
    syncUiView(windowSize);
    m_worldView.setCenter(targetPos + m_offset);
}

// ── 窗口尺寸变化 ──
void Camera::onWindowResized(sf::Vector2u windowSize) {
    const sf::Vector2f win(static_cast<float>(windowSize.x),
                           static_cast<float>(windowSize.y));
    // ★ 定格期间 update 不跑，世界 view 也得跟窗口
    m_worldView.setSize(win * m_zoom);
    syncUiView(windowSize);
}

// ── UI 视图对齐窗口像素 ──
void Camera::syncUiView(sf::Vector2u windowSize) {
    const sf::Vector2f win(static_cast<float>(windowSize.x),
                           static_cast<float>(windowSize.y));
    m_uiView.setSize(win);
    m_uiView.setCenter(win * 0.5f);
}

// ── 滚轮缩放 ──
// ★ 只改 zoom，不动视图尺寸：尺寸在下一帧 update / 本帧 onWindowResized 生效。
//   （定格时 update 早退 → 缩放不影响已定格的画面，与改动前一致。）
void Camera::zoomBy(float factor) {
    m_zoom *= factor;
    if (m_zoom < CAM_ZOOM_MIN) m_zoom = CAM_ZOOM_MIN;
    if (m_zoom > CAM_ZOOM_MAX) m_zoom = CAM_ZOOM_MAX;
}

// ── 开局 ──
void Camera::reset(sf::Vector2f targetPos) {
    m_zoom   = 1.0f;
    m_offset = sf::Vector2f(0.f, 0.f);
    m_worldView.setCenter(targetPos);
}
