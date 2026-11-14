#pragma once

#include <SFML/Audio/SoundBuffer.hpp>
#include <cstdint>
#include <vector>

// ============================================================
// RedNoise — 1/f² 红噪声（布朗噪声）程序生成
// ============================================================
// 算法（标准 1/f² 做法）：
//   白噪声 ──一阶泄漏积分器──▶ 红噪声
//       y[n] = LEAK_A · y[n-1] + w[n]
//   该滤波器的功率谱在拐点频率以上 ∝ 1/f²（即 -6 dB/oct），正是红噪声/布朗噪声；
//   泄漏系数 LEAK_A 越接近 1，拐点越低、低频成分越足。
// ============================================================
namespace RedNoise {

constexpr unsigned SAMPLE_RATE = 44100;      // 采样率 (Hz)
constexpr float DURATION_SEC = 2.0f;         // 循环体时长 (s)
constexpr float LEAK_A = 0.99f;              // 一阶泄漏系数（决定 1/f² 拐点）
constexpr float AMPLITUDE = 0.35f;           // 归一化后峰值占满量程的比例
constexpr float LOOP_XFADE_SEC = 0.05f;      // 首尾交叉淡化时长 (s)

// 生成单声道 16bit 红噪声采样。
// 长度 = SAMPLE_RATE × DURATION_SEC − SAMPLE_RATE × LOOP_XFADE_SEC（尾部已并入头部）。
std::vector<std::int16_t> makeSamples();

sf::SoundBuffer makeBuffer();

} // namespace RedNoise
