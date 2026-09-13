#include "ScreenFlash.h"
#include <algorithm>
#include <cmath>

// ============================================================
// 可调参数（白屏手感全在这四个数上）
// ============================================================
namespace {
constexpr float kFlashSeconds = 0.5f;    // 总时长（秒）
constexpr float kRefDist_m    = 1000.f;  // 参考距离：1 km
constexpr float kRefAlpha1km  = 128.f;   // 1 km 处的峰值 alpha（0..255）
constexpr float kMinDist_m    = 1.f;     // 距离下限：防除零；此距离下必然夹到 255
} // namespace

ScreenFlash& ScreenFlash::getInstance() {
    static ScreenFlash s;
    return s;
}

void ScreenFlash::trigger(sf::Vector2f nukePos) {
    const std::int64_t nowUs = m_clock.getElapsedTime().asMicroseconds();

    // 上一发已经散尽 → 丢弃旧峰值，免得把陈旧的高值当成新峰值
    if (static_cast<float>(nowUs - m_t0Us) >= kFlashSeconds * 1e6f)
        m_peak = 0.f;

    const float dx = nukePos.x - m_observer.x;
    const float dy = nukePos.y - m_observer.y;
    const float d  = std::sqrt(dx * dx + dy * dy);

    // 一次反比 + 夹断：1 km → 128，越近越亮直到全白 255
    const float peak = std::clamp(kRefAlpha1km * kRefDist_m / std::max(d, kMinDist_m),
                                  0.f, 255.f);

    m_peak = std::max(m_peak, peak);   // 连爆取更亮者
    m_t0Us = nowUs;                    // 并重新计时
}

float ScreenFlash::alpha() const {
    if (m_peak <= 0.f) return 0.f;

    const float u = static_cast<float>(m_clock.getElapsedTime().asMicroseconds() - m_t0Us) /
                    (kFlashSeconds * 1e6f);
    if (u >= 1.f || u < 0.f) return 0.f;

    const float f = 1.f - u;
    return m_peak * f * f;   // (1 − u)²：即时到峰、平滑归零
}
