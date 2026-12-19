#pragma once
#include <SFML/Audio/SoundBuffer.hpp>

// 程序化生成来袭告警 beep（单声道 PCM，单次提示音；节奏由告警系统控制）。
namespace MissileWarningSound {
sf::SoundBuffer makeBuffer();
}
