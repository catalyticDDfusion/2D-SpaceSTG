#include "RedNoise.h"

#include <SFML/Audio/SoundChannel.hpp>
#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace {

// 白噪声：均匀分布 [-1, 1]。
// 复用 main() 里 std::srand(std::time) 播下的种子（与项目既有随机用法一致）。
// 每次启动噪声序列不同；红噪声的听感不依赖具体序列，无需固定种子。
float whiteNoise() {
    const float u = static_cast<float>(std::rand()) / static_cast<float>(RAND_MAX);
    return u * 2.f - 1.f;
}

} // namespace

namespace RedNoise {

std::vector<std::int16_t> makeSamples() {
    const std::size_t total = static_cast<std::size_t>(SAMPLE_RATE * DURATION_SEC);
    const std::size_t xfade = static_cast<std::size_t>(SAMPLE_RATE * LOOP_XFADE_SEC);
    // ★ 参数守卫：上面几个常数由用户调，若把 DURATION_SEC 调到接近 LOOP_XFADE_SEC，
    //   下面的 total - xfade 会下溢并越界写 looped[]。此处直接拒绝退化参数（返回空 → 静音）。
    if (total <= xfade * 2) return {};

    // ── 1) 白噪声过一阶泄漏积分器 → 功率谱 ∝ 1/f²（红噪声）──
    std::vector<float> raw(total, 0.f);
    float y = 0.f;
    for (std::size_t i = 0; i < total; ++i) {
        y = LEAK_A * y + whiteNoise();
        raw[i] = y;
    }

    // ── 2) 按峰值归一化到满量程，再乘 AMPLITUDE（留余量，避免压过其它音效）──
    float peak = 0.f;
    for (const float v : raw) peak = std::max(peak, std::fabs(v));
    const float gain = (peak > 0.f) ? (AMPLITUDE / peak) : 0.f;
    for (float& v : raw) v *= gain;

    // ── 3) 首尾交叉淡化：把尾部 xfade 段淡入头部，尾部丢弃 ──
    //    结果长度 = total - xfade。循环回卷时 looped[末尾] → looped[0] 波形连续，无爆音。
    const std::size_t len = total - xfade;
    std::vector<float> looped(len, 0.f);
    for (std::size_t k = 0; k < xfade; ++k) {
        const float t = static_cast<float>(k) / static_cast<float>(xfade); // 0 → 1
        looped[k] = raw[k] * t + raw[len + k] * (1.f - t);
    }
    for (std::size_t k = xfade; k < len; ++k) looped[k] = raw[k];

    // ── 4) 转 16bit 定点（钳位后缩放，SFML 缓冲要求 int16）──
    std::vector<std::int16_t> out(len, 0);
    for (std::size_t k = 0; k < len; ++k)
        out[k] = static_cast<std::int16_t>(std::clamp(looped[k], -1.f, 1.f) * 32767.f);
    return out;
}

sf::SoundBuffer makeBuffer() {
    const std::vector<std::int16_t> samples = makeSamples();
    sf::SoundBuffer buffer;

    // 退化参数（makeSamples 返回空）→ 返回空缓冲（静音），不崩
    if (samples.empty()) return buffer;

    // 装载失败同样留空缓冲（loadFromSamples 带 [[nodiscard]]，必须接返回值）
    if (!buffer.loadFromSamples(samples.data(),
                                static_cast<std::uint64_t>(samples.size()),
                                1u, // 声道数 = 1（单声道）
                                SAMPLE_RATE,
                                {sf::SoundChannel::Mono})) {
        return sf::SoundBuffer{};
    }
    return buffer;
}

} // namespace RedNoise
