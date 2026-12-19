#include "MissileWarningSound.h"

#include <SFML/Audio/SoundChannel.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace {

constexpr unsigned kSampleRate = 44100;
constexpr float    kDuration_s = 0.055f;   // 单声 beep 时长
constexpr float    kToneHz     = 880.f;    // 基频 A5
constexpr float    kOvertone   = 0.18f;    // 二倍频混入比例
constexpr float    kAttack_s   = 0.004f;   // 起音，避免爆音
constexpr float    kRelease_s  = 0.022f;   // 尾音淡出
constexpr float    kOutputPeak = 0.72f;    // 归一化输出峰值
constexpr double   kTwoPi      = 6.283185307179586476925286766559;

}  // namespace

namespace MissileWarningSound {

sf::SoundBuffer makeBuffer() {
    const std::size_t total = static_cast<std::size_t>(kSampleRate * kDuration_s);
    if (total == 0) return {};

    std::vector<float> raw(total, 0.f);
    double phase = 0.0;
    for (std::size_t i = 0; i < total; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        phase += kTwoPi * static_cast<double>(kToneHz) / static_cast<double>(kSampleRate);
        if (phase > kTwoPi) phase -= kTwoPi;
        const float attack  = std::clamp(t / kAttack_s, 0.f, 1.f);
        const float release = std::clamp((kDuration_s - t) / kRelease_s, 0.f, 1.f);
        raw[i] = (std::sin(phase) + kOvertone * std::sin(2.0 * phase))
               * attack * release;
    }

    float peak = 0.f;
    for (float v : raw) peak = std::max(peak, std::fabs(v));
    const float gain = (peak > 1e-6f) ? (kOutputPeak / peak) : 0.f;

    std::vector<std::int16_t> samples(total, 0);
    for (std::size_t i = 0; i < total; ++i) {
        samples[i] = static_cast<std::int16_t>(
            std::clamp(raw[i] * gain, -1.f, 1.f) * 32767.f);
    }

    sf::SoundBuffer buffer;
    if (!buffer.loadFromSamples(samples.data(),
                                static_cast<std::uint64_t>(samples.size()),
                                1u, kSampleRate, {sf::SoundChannel::Mono}))
        return {};
    return buffer;
}

}  // namespace MissileWarningSound
