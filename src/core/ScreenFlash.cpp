#include "ScreenFlash.h"
#include "../contract/WarheadDef.h"   // Warheads::NUKE_10KT：参考当量
#include <algorithm>
#include <cmath>

// ============================================================
// 可调参数（白屏手感全在这五个数上）
// ============================================================
namespace {
constexpr float kFlashSeconds = 0.4f;    // 总时长（秒）
constexpr float kHoldFraction = 0.30f;    // 峰值保持占比（模拟过曝留存）
constexpr float kRefDist_m    = 1000.f;  // 参考距离：1 km
constexpr float kRefAlpha1km  = 128.f;   // 1 km 处的峰值 alpha（0..255）
constexpr float kFlashBrightnessGain = 5.f;   // 核爆白屏的统一亮度倍率
constexpr float kMinDist_m    = 1.f;     // 距离下限：防除零；此距离下必然夹到 255
const float kRefYield_J = Warheads::NUKE_10KT.yield_J;   // 参考当量：10kt
} // namespace

ScreenFlash& ScreenFlash::getInstance() {
    static ScreenFlash s;
    return s;
}

void ScreenFlash::trigger(sf::Vector2f nukePos, float yield_J) {
    const std::int64_t nowUs = m_clock.getElapsedTime().asMicroseconds();

    if (static_cast<float>(nowUs - m_t0Us) >= kFlashSeconds * 1e6f)
        m_peak = 0.f;

    const float dx = nukePos.x - m_observer.x;
    const float dy = nukePos.y - m_observer.y;
    const float d  = std::sqrt(dx * dx + dy * dy);
    const float yieldRatio = (yield_J > 0.f && std::isfinite(yield_J))
        ? yield_J / kRefYield_J : 0.f;

    const float peak = std::clamp(kRefAlpha1km * kFlashBrightnessGain
                                   * kRefDist_m / std::max(d, kMinDist_m)
                                   * std::sqrt(yieldRatio),
                                  0.f, 255.f);

    m_peak = std::max(m_peak, peak);   // 连爆取更亮者
    m_t0Us = nowUs;
}

float ScreenFlash::alpha() const {
    if (m_peak <= 0.f) return 0.f;

    const float u = static_cast<float>(m_clock.getElapsedTime().asMicroseconds() - m_t0Us) /
                    (kFlashSeconds * 1e6f);
    if (u >= 1.f || u < 0.f) return 0.f;

    if (u <= kHoldFraction) return m_peak;
    const float f = 1.f - (u - kHoldFraction) / (1.f - kHoldFraction);
    return m_peak * f * f;   // 保持段之后 (1 − u)² 平滑归零
}
