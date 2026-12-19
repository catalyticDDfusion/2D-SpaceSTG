#pragma once

#include <SFML/Audio/SoundBuffer.hpp>
#include <cstdint>
#include <vector>

// ============================================================
// UiSound — 程序化生成的界面点击/切换音效
// ============================================================
// 不使用音频素材：短促方波脉冲与双音阶组成 16bit 风格的界面反馈。
namespace UiSound {

constexpr unsigned kSampleRate = 44100;
constexpr float    kChipDrive  = 2.6f;        // tanh 方波化驱动
constexpr float    kOutputPeak = 0.65f;       // 归一化峰值

// 点击音：极短的塑料/鼠标按键式脉冲（噪声瞬态 + 快速衰减的芯片音）。
constexpr float kClickDuration_s  = 0.028f;
constexpr float kClickStartHz     = 1760.f;
constexpr float kClickEndHz       = 880.f;
constexpr float kClickDrop_s      = 0.004f;
constexpr float kClickDecay_s     = 0.0045f;
constexpr float kClickNoiseLevel  = 0.35f;
constexpr float kClickNoiseDecay_s = 0.0012f;
constexpr float kClickVolume     = 20.f;

// 切换音：两个依次升高的短音阶。
constexpr float kSwitchDuration_s = 0.080f;
constexpr float kSwitchFirstHz    = 440.f;
constexpr float kSwitchSecondHz   = 880.f;
constexpr float kSwitchStep_s     = 0.036f;
constexpr float kSwitchAttack_s   = 0.0006f;
constexpr float kSwitchDecay_s    = 0.018f;
constexpr float kSwitchVolume     = 22.f;

std::vector<std::int16_t> makeClickSamples();
std::vector<std::int16_t> makeSwitchSamples();
sf::SoundBuffer makeClickBuffer();
sf::SoundBuffer makeSwitchBuffer();

void playClick();    // 需先注册 "ui_click"
void playSwitch();   // 需先注册 "ui_switch"

} // namespace UiSound
