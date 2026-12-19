#include "UiSound.h"
#include "music.h"

#include <SFML/Audio/SoundChannel.hpp>
#include <algorithm>
#include <cmath>
#include <random>

namespace UiSound {

namespace {
constexpr double kTwoPi = 6.283185307179586476925286766559;

std::vector<std::int16_t> toPcm(const std::vector<float>& raw) {
    float peak = 0.f;
    for (float v : raw) peak = std::max(peak, std::fabs(v));
    const float gain = (peak > 1e-6f) ? (kOutputPeak / peak) : 0.f;

    std::vector<std::int16_t> out(raw.size(), 0);
    for (std::size_t i = 0; i < raw.size(); ++i)
        out[i] = static_cast<std::int16_t>(
            std::clamp(raw[i] * gain, -1.f, 1.f) * 32767.f);
    return out;
}

sf::SoundBuffer bufferFrom(const std::vector<std::int16_t>& samples) {
    sf::SoundBuffer buffer;
    if (samples.empty()) return buffer;
    if (!buffer.loadFromSamples(samples.data(),
                                static_cast<std::uint64_t>(samples.size()),
                                1u, kSampleRate, {sf::SoundChannel::Mono}))
        return sf::SoundBuffer{};
    return buffer;
}

float chipWave(double phase) {
    return std::tanh(kChipDrive * static_cast<float>(std::sin(phase)));
}
} // namespace

std::vector<std::int16_t> makeClickSamples() {
    const std::size_t total = static_cast<std::size_t>(kSampleRate * kClickDuration_s);
    if (total == 0 || kSampleRate == 0) return {};

    std::vector<float> raw(total, 0.f);
    std::mt19937 noiseRng(0x51C1u);
    std::uniform_real_distribution<float> white(-1.f, 1.f);
    // 从波形峰值起振，首帧即达到最大音量，不做起音爬升。
    double phase = 0.5 * kTwoPi;
    const float pitchRatio = kClickEndHz / kClickStartHz;
    for (std::size_t i = 0; i < total; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        const float drop = std::clamp(t / kClickDrop_s, 0.f, 1.f);
        const float frequency = kClickStartHz * std::pow(pitchRatio, drop);
        phase += kTwoPi * static_cast<double>(frequency) / static_cast<double>(kSampleRate);
        if (phase > kTwoPi) phase -= kTwoPi;

        const float decay = std::exp(-t / kClickDecay_s);
        const float tail = std::max(0.f, 1.f - t / kClickDuration_s);
        const float noise = (i == 0) ? 0.f
            : white(noiseRng) * kClickNoiseLevel * std::exp(-t / kClickNoiseDecay_s);
        raw[i] = chipWave(phase) * decay * tail * tail + noise;
    }
    return toPcm(raw);
}

std::vector<std::int16_t> makeSwitchSamples() {
    const std::size_t total = static_cast<std::size_t>(kSampleRate * kSwitchDuration_s);
    if (total == 0 || kSampleRate == 0) return {};

    std::vector<float> raw(total, 0.f);
    for (std::size_t i = 0; i < total; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        const bool second = (t >= kSwitchStep_s);
        const float localT = second ? t - kSwitchStep_s : t;
        const float speed = second ? kSwitchSecondHz : kSwitchFirstHz;
        const float segmentLen = second ? kSwitchDuration_s - kSwitchStep_s
                                        : kSwitchStep_s;
        const double phase = kTwoPi * static_cast<double>(speed)
                           * static_cast<double>(localT);
        const float attack = std::clamp(localT / kSwitchAttack_s, 0.f, 1.f);
        const float decay = std::exp(-localT / kSwitchDecay_s);
        const float tail = std::max(0.f, 1.f - localT / std::max(segmentLen, 0.001f));
        raw[i] = chipWave(phase) * attack * decay * tail * tail;
    }
    return toPcm(raw);
}

sf::SoundBuffer makeClickBuffer() {
    return bufferFrom(makeClickSamples());
}

sf::SoundBuffer makeSwitchBuffer() {
    return bufferFrom(makeSwitchSamples());
}

void playClick() {
    SoundEffectPlayer::getInstance().play("ui_click", kClickVolume);
}

void playSwitch() {
    SoundEffectPlayer::getInstance().play("ui_switch", kSwitchVolume);
}

} // namespace UiSound
