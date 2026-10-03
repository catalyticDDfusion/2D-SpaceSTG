#include "GameSettings.h"
#include "Palette.h"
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

void GameSettings::setUiColor(int i, int c, int v) {
    if (i < 0 || i > 2 || c < 0 || c > 2) return;
    m_uiColor[i][c] = std::clamp(v, 0, 255);
}

void GameSettings::setUiAlpha(int i, int v) {
    if (i < 0 || i > 3) return;
    m_uiAlpha[i] = std::clamp(v, 0, 255);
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
        } else if (key == "window_mode") {
            try {
                m_windowMode = (std::stoi(val) == 1) ? WindowMode::BorderedMaximized
                                                     : WindowMode::Borderless;
            } catch (...) {}
        } else if (key.rfind("ui_color", 0) == 0) {
            // ui_color<i>_<r|g|b>，i = 0..2
            if (key.size() >= 11) {
                const int i = key[8] - '0';
                const char ch = key[10];
                const int c = (ch == 'r') ? 0 : (ch == 'g') ? 1 : (ch == 'b') ? 2 : -1;
                if (c >= 0) { try { setUiColor(i, c, std::stoi(val)); } catch (...) {} }
            }
        } else if (key.rfind("ui_alpha", 0) == 0) {
            if (key.size() >= 9) {
                const int i = key[8] - '0';
                try { setUiAlpha(i, std::stoi(val)); } catch (...) {}
            }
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
    out << "window_mode=" << static_cast<int>(m_windowMode) << "\n";
    for (int i = 0; i < 3; ++i) {
        out << "ui_color" << i << "_r=" << m_uiColor[i][0] << "\n";
        out << "ui_color" << i << "_g=" << m_uiColor[i][1] << "\n";
        out << "ui_color" << i << "_b=" << m_uiColor[i][2] << "\n";
    }
    for (int i = 0; i < 4; ++i) {
        out << "ui_alpha" << i << "=" << m_uiAlpha[i] << "\n";
    }
}

// ============================================================
// 配色启动引导
// ============================================================
// ★ 时机要求：必须比所有 layout 里的 `inline const sf::Color X = Palette::alpha(...)`
//   的静态初始化更早。那些派生色只在静态初始化时算一次，一旦排在我们之后，
//   它们就会拿到默认配色 —— 这正是需要“运行优先级最高”的原因。
//   用 GCC 的 init_priority(101)（默认优先级 65535，0..100 被实现保留）。
//   非 GCC 编译器没有等价物，会在 main() 顶部再补调一次（见 main.cpp）。
// ============================================================
void Palette::applyUiColors() {
    const GameSettings& gs = GameSettings::getInstance();
    const auto c8 = [](int v) { return static_cast<std::uint8_t>(v); };

    Palette::BLUE  = sf::Color(c8(gs.uiColor(0, 0)), c8(gs.uiColor(0, 1)), c8(gs.uiColor(0, 2)));
    Palette::GREEN = sf::Color(c8(gs.uiColor(1, 0)), c8(gs.uiColor(1, 1)), c8(gs.uiColor(1, 2)));
    Palette::RED   = sf::Color(c8(gs.uiColor(2, 0)), c8(gs.uiColor(2, 1)), c8(gs.uiColor(2, 2)));

    Palette::A_SURFACE = c8(gs.uiAlpha(0));
    Palette::A_TRACE   = c8(gs.uiAlpha(1));
    Palette::A_LABEL   = c8(gs.uiAlpha(2));
    Palette::A_EMPH    = c8(gs.uiAlpha(3));
}

namespace {
struct ColorBootstrap {
    ColorBootstrap() {
        GameSettings::getInstance().load("data/settings.txt");
        Palette::applyUiColors();
    }
};
#if defined(__GNUC__)
ColorBootstrap g_colorBootstrap __attribute__((init_priority(101)));
#endif
} // namespace
