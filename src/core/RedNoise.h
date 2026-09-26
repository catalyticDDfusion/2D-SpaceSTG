#pragma once

#include <SFML/Audio/SoundBuffer.hpp>
#include <cstdint>
#include <vector>

// ============================================================
// RedNoise — 1/f² 红噪声（布朗噪声）程序生成
// ============================================================
// 用途：按指令【暂时】替换引擎推力音效 —— 不再加载 assets/thrust.ogg，
//       改为运行时程序生成红噪声（见 src/main.cpp 的 "thrust" 注册处）。
//
// 算法（标准 1/f² 做法，参数由用户审批，见下方常量）：
//   白噪声 ──一阶泄漏积分器──▶ 红噪声
//       y[n] = LEAK_A · y[n-1] + w[n]
//   该滤波器的功率谱在拐点频率以上 ∝ 1/f²（即 -6 dB/oct），正是红噪声/布朗噪声；
//   泄漏系数 LEAK_A 越接近 1，拐点越低、低频成分越足。泄漏项同时避免直流无限累积。
//
// 循环无缝：
//   引擎音是循环播放的 looped sound（ShipPlayer::executeCommand 里 playLooped）。
//   若直接把生成结果首尾相接，接缝处波形不连续 → 每圈一次爆音（click）。
//   故将【尾部 LOOP_XFADE_SEC 段】交叉淡化进【头部】，并丢弃尾部，使循环天然连续。
// ============================================================
namespace RedNoise {

// ── 参数（★ AGENT.md：常数集中于此、可改、有注释；数值待你审批）──
constexpr unsigned SAMPLE_RATE = 44100;      // 采样率 (Hz)
constexpr float DURATION_SEC = 2.0f;         // 循环体时长 (s)
constexpr float LEAK_A = 0.99f;              // 一阶泄漏系数（决定 1/f² 拐点）
constexpr float AMPLITUDE = 0.35f;           // 归一化后峰值占满量程的比例
constexpr float LOOP_XFADE_SEC = 0.05f;      // 首尾交叉淡化时长 (s)

// 生成单声道 16bit 红噪声采样。
// ★ 纯数据、无副作用，便于单独核对波形与幅度。
// 长度 = SAMPLE_RATE × DURATION_SEC − SAMPLE_RATE × LOOP_XFADE_SEC（尾部已并入头部）。
std::vector<std::int16_t> makeSamples();

// 把 makeSamples() 包成 SFML 缓冲（单声道 / SAMPLE_RATE），
// 供 SoundEffectPlayer::registerBuffer 注册后直接 playLooped。
sf::SoundBuffer makeBuffer();

} // namespace RedNoise
