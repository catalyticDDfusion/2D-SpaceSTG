#include "CiwsSound.h"
#include "music.h"

#include <SFML/Audio/SoundChannel.hpp>
#include <algorithm>
#include <cmath>
#include <random>

namespace CiwsSound {

namespace {
constexpr double kTwoPi = 6.283185307179586476925286766559;
} // namespace

std::vector<std::int16_t> makeSamples() {
    const std::size_t total = static_cast<std::size_t>(kSampleRate * kDuration_s);
    if (total == 0 || kSampleRate == 0) return {};

    std::vector<float> samples(total, 0.f);
    std::mt19937 rng(0xC1A5u);
    std::uniform_real_distribution<float> white(-1.f, 1.f);
    const float lowPassAlpha =
        1.f - std::exp(-static_cast<float>(kTwoPi) * kLowPassCutoffHz /
                       static_cast<float>(kSampleRate));
    const float pitchRatio = kPitchEndHz / kPitchStartHz;

    double phase = 0.0;
    float lowPassedNoise = 0.f;
    for (std::size_t i = 0; i < total; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        const float drop = std::clamp(t / kPitchDrop_s, 0.f, 1.f);
        const float frequency = kPitchStartHz * std::pow(pitchRatio, drop);
        phase += kTwoPi * static_cast<double>(frequency) / static_cast<double>(kSampleRate);
        if (phase > kTwoPi) phase -= kTwoPi;

        const float attack = std::clamp(t / kAttack_s, 0.f, 1.f);
        const float thump = static_cast<float>(std::sin(phase)) * std::exp(-t / kThumpDecay_s);

        lowPassedNoise += lowPassAlpha * (white(rng) - lowPassedNoise);
        const float noise = lowPassedNoise * std::exp(-t / kNoiseDecay_s);

        const float raw = thump * kThumpLevel + noise * kNoiseLevel;
        const float tail = std::max(0.f, 1.f - t / kDuration_s);
        samples[i] = std::tanh(raw * kSaturationDrive) * attack * tail * tail;
    }

    float peak = 0.f;
    for (float v : samples) peak = std::max(peak, std::fabs(v));
    const float gain = (peak > 1e-6f) ? (kOutputPeak / peak) : 0.f;

    std::vector<std::int16_t> out(total, 0);
    for (std::size_t i = 0; i < total; ++i)
        out[i] = static_cast<std::int16_t>(
            std::clamp(samples[i] * gain, -1.f, 1.f) * 32767.f);
    return out;
}

sf::SoundBuffer makeBuffer() {
    const std::vector<std::int16_t> samples = makeSamples();
    sf::SoundBuffer buffer;
    if (samples.empty()) return buffer;
    if (!buffer.loadFromSamples(samples.data(),
                                static_cast<std::uint64_t>(samples.size()),
                                1u, kSampleRate, {sf::SoundChannel::Mono}))
        return sf::SoundBuffer{};
    return buffer;
}

void playRound() {
    static std::mt19937 rng(std::random_device{}());
    std::uniform_real_distribution<float> jitter(-kShotJitter, kShotJitter);
    const float volume = kPlayVolume * (1.f + jitter(rng));
    const float pitch  = 1.f + jitter(rng);
    SoundEffectPlayer::getInstance().play("ciws", volume, pitch);
}

} // namespace CiwsSound
