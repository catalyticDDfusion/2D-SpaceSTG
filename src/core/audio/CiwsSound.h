#pragma once

#include <SFML/Audio/SoundBuffer.hpp>
#include <cstdint>
#include <vector>

// ============================================================
// CiwsSound — 程序化生成的舰内 CIWS 单发炮声
// ============================================================
// 单发由「正弦下坠锤音 + 一阶低通白噪声 + tanh 饱和」合成；不读取音频素材。
namespace CiwsSound {

// 波形可调参数（采样率、时长与声学包络）。
constexpr unsigned kSampleRate       = 44100;
constexpr float    kDuration_s       = 0.14f;      // 单发尾音时长（秒）
constexpr float    kPitchStartHz     = 220.f;      // 炮闩锤音起始频率（Hz）
constexpr float    kPitchEndHz       = 45.f;       // 下坠终点频率（Hz）
constexpr float    kPitchDrop_s      = 0.018f;     // 频率下坠用时（秒）
constexpr float    kLowPassCutoffHz  = 1500.f;     // 一阶低通截止频率（Hz）
constexpr float    kAttack_s         = 0.0015f;    // 起音时间（秒）
constexpr float    kThumpDecay_s     = 0.060f;     // 锤音衰减时间常数（秒）
constexpr float    kNoiseDecay_s     = 0.045f;     // 闷响噪声衰减时间常数（秒）
constexpr float    kThumpLevel       = 1.0f;       // 锤音混入比例
constexpr float    kNoiseLevel       = 0.65f;      // 低通噪声混入比例
constexpr float    kSaturationDrive  = 3.0f;       // tanh 前的驱动增益
constexpr float    kOutputPeak       = 0.85f;      // 归一化后的输出峰值

// 每发播放参数：体积与音高做 ±6% 微扰，避免等间隔金属敲击感。
constexpr float    kPlayVolume       = 18.f;       // 单发播放音量（受 SFX 主音量缩放）
constexpr float    kShotJitter       = 0.06f;      // 每发音量/音高随机扰动幅度

// 生成单声道 16bit 单发采样。
std::vector<std::int16_t> makeSamples();

// 生成可直接注册到 SoundEffectPlayer 的缓冲。
sf::SoundBuffer makeBuffer();

// 按每发随机音量/音高播放一次（需先注册名为 "ciws" 的缓冲）。
void playRound();

} // namespace CiwsSound
