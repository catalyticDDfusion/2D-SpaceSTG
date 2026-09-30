#include "GameSettings.h"
#include <algorithm>
#include <fstream>

GameSettings& GameSettings::getInstance() {
    static GameSettings instance;
    return instance;
}

void GameSettings::setCameraLookAheadStrength(float s) {
    m_camLookStrength = std::clamp(s, 0.f, 1.f);
}

void GameSettings::setMusicVolume(float v) {
    m_musicVolume = std::clamp(v, 0.f, 1.f);
}

void GameSettings::setSfxVolume(float v) {
    m_sfxVolume = std::clamp(v, 0.f, 1.f);
}

void GameSettings::load(const std::string& path) {
    m_path = path;

    std::ifstream in(path);
    if (!in) return;   // 文件不存在 → 保持默认值

    std::string line;
    while (std::getline(in, line)) {
        const auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = line.substr(0, eq);
        const std::string val = line.substr(eq + 1);

        if (key == "camera_lookahead_enabled") {
            m_camLookEnabled = (val == "1" || val == "true");
        } else if (key == "camera_lookahead_strength") {
            try {
                setCameraLookAheadStrength(std::stof(val));
            } catch (...) {
                // 数值损坏 → 忽略该行，保持当前值
            }
        } else if (key == "music_enabled") {
            m_musicEnabled = (val == "1" || val == "true");
        } else if (key == "music_volume") {
            try { setMusicVolume(std::stof(val)); } catch (...) {}
        } else if (key == "sfx_volume") {
            try { setSfxVolume(std::stof(val)); } catch (...) {}
        }
    }
}

void GameSettings::save() const {
    std::ofstream out(m_path);
    if (!out) return;
    out << "camera_lookahead_enabled=" << (m_camLookEnabled ? 1 : 0) << "\n";
    out << "camera_lookahead_strength=" << m_camLookStrength << "\n";
    out << "music_enabled=" << (m_musicEnabled ? 1 : 0) << "\n";
    out << "music_volume=" << m_musicVolume << "\n";
    out << "sfx_volume=" << m_sfxVolume << "\n";
}
