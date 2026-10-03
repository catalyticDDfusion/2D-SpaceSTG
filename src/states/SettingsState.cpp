#include "SettingsState.h"
#include "Utility.h"
#include "GameSettings.h"
#include "../ui/layout/CommonLayout.h"   // PLAYER_BLUE（旋钮色）
#include "../world/music.h"     // MusicPlayer（背景音乐总开关）
#include <algorithm>
#include <cstdio>

// ============================================================
// 布局常量（页面内私有；改设置页排版只动这里）
// ============================================================
namespace {
constexpr float kTitleY      = 100.f;   // 标题 y
constexpr float kRowY        = 300.f;   // 首个设置行 y（视野随动）
constexpr float kRow2Y       = 430.f;   // 第二个设置行 y（背景音乐开关）
constexpr float kVol1Y       = 560.f;   // BGM 音量行 y
constexpr float kVol2Y       = 690.f;   // 音效音量行 y
constexpr float kLabelX      = 300.f;   // 设置项标签 x
constexpr float kToggleW     = 120.f;
constexpr float kToggleH     = 44.f;
constexpr float kWinModeX    = 780.f;   // 窗口模式行 x（背景音乐行右侧空位）
constexpr float kWinToggleW  = 200.f;
constexpr float kTrackX      = 500.f;   // 滑条轨道 x
constexpr float kTrackW      = 400.f;
constexpr float kTrackH      = 14.f;
constexpr float kKnobW       = 16.f;
constexpr float kKnobH       = 28.f;
constexpr float kValueX      = 940.f;   // 强度文本 x
constexpr float kHitPadY     = 12.f;    // 滑条命中区上下加宽

// ── UI 配色区块（重启生效）──
//   左列 = 3 基础色（每行 R/G/B 三根滑条）；右列 = 4 档 alpha（每行一根）
constexpr float kPalTitleY    = 760.f;  // 区块标题 y
constexpr float kPalY0        = 830.f;  // 两列首行 y
constexpr float kPalRowH      = 56.f;   // 色行行距（要留出 R/G/B 小标）
constexpr float kPalTrackX0   = 430.f;  // 色行第 1 根滑条 x
constexpr float kPalTrackW    = 105.f;  // 色行滑条宽
constexpr float kPalTrackGap  = 25.f;   // 色行滑条间距
constexpr float kPalValueX    = 810.f;  // 色行数值 x（"96, 144, 255"）
constexpr float kPalAlphaX    = 1000.f; // alpha 列标签 x
constexpr float kPalAlphaRowH = 48.f;   // alpha 行行距
constexpr float kPalAlphaTrX  = 1130.f; // alpha 滑条 x
constexpr float kPalAlphaTrW  = 290.f;  // alpha 滑条宽
constexpr float kPalAlphaValX = 1440.f; // alpha 数值 x
constexpr float kPalBarH      = 12.f;   // 轨道高
constexpr float kPalKnobW     = 12.f;
constexpr float kPalKnobH     = 22.f;
constexpr float kPalBarDY     = 6.f;    // 轨道相对行 y
constexpr float kPalCapDY     = -22.f;  // R/G/B 小标相对行 y
} // namespace

SettingsState::SettingsState()
{
    m_titleText.setText("Settings");
    m_titleText.setCharacterSize(48);
    m_titleText.setColor(sf::Color::White);

    m_backButton.setText("Back");
    m_backButton.setSize(sf::Vector2f(160.f, 50.f));

    m_background.setFillColor(sf::Color(20, 20, 40, 255));

    // ── 视野随动设置 ──
    m_lookLabel.setText("Camera Look-ahead");
    m_lookLabel.setCharacterSize(24);
    m_lookLabel.setColor(sf::Color::White);

    m_lookToggle.setSize(sf::Vector2f(kToggleW, kToggleH));

    m_track.setSize(sf::Vector2f(kTrackW, kTrackH));
    m_track.setFillColor(sf::Color(80, 90, 110, 220));

    m_knob.setSize(sf::Vector2f(kKnobW, kKnobH));
    m_knob.setFillColor(CommonLayout::playerBlueAlpha(255));

    m_lookValue.setCharacterSize(24);
    m_lookValue.setColor(sf::Color::White);

    // 开关：切换启用状态并立即存盘
    m_lookToggle.setCallback([this]() {
        GameSettings& gs = GameSettings::getInstance();
        gs.setCameraLookAheadEnabled(!gs.cameraLookAheadEnabled());
        gs.save();
        refreshLookUi();
    });

    // ── 背景音乐开关（复用同一个 ON/OFF 开关模式）──
    m_musicLabel.setText("Background Music");
    m_musicLabel.setCharacterSize(24);
    m_musicLabel.setColor(sf::Color::White);

    m_musicToggle.setSize(sf::Vector2f(kToggleW, kToggleH));

    // 开关：切换音乐总开关 → ① 立刻生效（MusicPlayer 内部门控）
    //                       ② 写盘（下次启动仍保持该状态）
    m_musicToggle.setCallback([this]() {
        GameSettings& gs = GameSettings::getInstance();
        gs.setMusicEnabled(!gs.musicEnabled());
        MusicPlayer::getInstance().setEnabled(gs.musicEnabled());
        gs.save();
        refreshMusicUi();
    });

    // ── 窗口模式（两档循环；重启生效）──
    m_winModeLabel.setText("Window Mode");
    m_winModeLabel.setCharacterSize(24);
    m_winModeLabel.setColor(sf::Color::White);

    m_winModeToggle.setSize(sf::Vector2f(kWinToggleW, kToggleH));
    m_winModeToggle.setCallback([this]() {
        GameSettings& gs = GameSettings::getInstance();
        const bool bordered = (gs.windowMode() == GameSettings::WindowMode::BorderedMaximized);
        gs.setWindowMode(bordered ? GameSettings::WindowMode::Borderless
                                  : GameSettings::WindowMode::BorderedMaximized);
        gs.save();
        refreshWindowModeUi();
    });

    // ── 音量滑条（BGM / 音效）：同一个「标签 + 滑条 + 数值」布局 ──
    m_bgmRow.label.setText("Music Volume");
    m_sfxRow.label.setText("Sound Effects");
    for (VolumeRow* r : {&m_bgmRow, &m_sfxRow}) {
        r->label.setCharacterSize(24);
        r->label.setColor(sf::Color::White);
        r->value.setCharacterSize(24);
        r->value.setColor(sf::Color::White);
        r->track.setSize(sf::Vector2f(kTrackW, kTrackH));
        r->track.setFillColor(sf::Color(80, 90, 110, 220));
        r->knob.setSize(sf::Vector2f(kKnobW, kKnobH));
        r->knob.setFillColor(CommonLayout::playerBlueAlpha(255));
    }

    // ── UI 配色（重启生效）：3 基础色 + 4 档 alpha ──
    m_paletteTitle.setText("UI Palette  (Color 1/2/3 = 蓝/绿/红 · Alpha 1-4 = 背景/浅色/中等/强调 · 重启生效)");
    m_paletteTitle.setCharacterSize(22);
    m_paletteTitle.setColor(sf::Color::White);

    static const char* kPalLabel[7] = {
        "Color 1", "Color 2", "Color 3", "Alpha 1", "Alpha 2", "Alpha 3", "Alpha 4"
    };
    static const char* kChannelCap[3] = { "R", "G", "B" };
    for (int i = 0; i < 7; ++i) {
        PaletteRow& r = m_palette[i];
        r.channels = (i < 3) ? 3 : 1;
        r.label.setText(kPalLabel[i]);
        r.label.setCharacterSize(22);
        r.label.setColor(sf::Color::White);
        r.value.setCharacterSize(22);
        r.value.setColor(sf::Color::White);
        for (int c = 0; c < 3; ++c) {
            r.cap[c].setText(kChannelCap[c]);
            r.cap[c].setCharacterSize(16);
            r.cap[c].setColor(sf::Color(180, 180, 200));
            r.track[c].setSize(sf::Vector2f(kPalTrackW, kPalBarH));
            r.track[c].setFillColor(sf::Color(80, 90, 110, 220));
            r.knob[c].setSize(sf::Vector2f(kPalKnobW, kPalKnobH));
            r.knob[c].setFillColor(CommonLayout::playerBlueAlpha(255));
        }
    }
}

void SettingsState::onEnter() {
    refreshLookUi();
    refreshMusicUi();
    refreshWindowModeUi();
    refreshVolumeUi();
    refreshPaletteUi();
}

void SettingsState::onExit() {
}

// ============================================================
// 滑条几何 / 交互
// ============================================================

sf::FloatRect SettingsState::trackHit(const sf::RectangleShape& track) const {
    const sf::Vector2f p = track.getPosition();
    const sf::Vector2f s = track.getSize();
    return sf::FloatRect({p.x, p.y - kHitPadY}, {s.x, s.y + kHitPadY * 2.f});
}

void SettingsState::applyStrengthFromMouse(float mouseX) {
    const float x0 = m_track.getPosition().x;
    const float w  = m_track.getSize().x;
    const float v  = std::clamp((mouseX - x0) / w, 0.f, 1.f);
    GameSettings::getInstance().setCameraLookAheadStrength(v);
    refreshLookUi();
}

void SettingsState::refreshLookUi() {
    GameSettings& gs = GameSettings::getInstance();

    m_lookToggle.setText(gs.cameraLookAheadEnabled() ? "ON" : "OFF");

    char buf[16];
    std::snprintf(buf, sizeof(buf), "%d%%",
                  static_cast<int>(gs.cameraLookAheadStrength() * 100.f + 0.5f));
    m_lookValue.setText(buf);

    // 滑块位置：中心对齐强度对应轨道位置
    const float cx = m_track.getPosition().x + gs.cameraLookAheadStrength() * kTrackW;
    m_knob.setPosition({cx - kKnobW * 0.5f,
                        m_track.getPosition().y + (kTrackH - kKnobH) * 0.5f});
}

// 背景音乐开关：文本与 GameSettings 同步（开关点击时已存盘）
void SettingsState::refreshMusicUi() {
    m_musicToggle.setText(GameSettings::getInstance().musicEnabled() ? "ON" : "OFF");
}

// 窗口模式开关：文本与 GameSettings 同步（点击时已存盘；重启后建窗生效）
void SettingsState::refreshWindowModeUi() {
    const bool bordered = (GameSettings::getInstance().windowMode()
                           == GameSettings::WindowMode::BorderedMaximized);
    m_winModeToggle.setText(bordered ? "Maximized" : "Borderless");
}

// 音量行：文本取百分比、滑块按音量定位（轨道位置每帧会变 ⇒ 每帧重算）
void SettingsState::refreshVolumeUi() {
    const GameSettings& gs = GameSettings::getInstance();
    VolumeRow* rows[2] = {&m_bgmRow, &m_sfxRow};
    const float vals[2] = {gs.musicVolume(), gs.sfxVolume()};
    for (int i = 0; i < 2; ++i) {
        char buf[16];
        std::snprintf(buf, sizeof(buf), "%d%%", static_cast<int>(vals[i] * 100.f + 0.5f));
        rows[i]->value.setText(buf);
        const float cx = rows[i]->track.getPosition().x + vals[i] * kTrackW;
        rows[i]->knob.setPosition({cx - kKnobW * 0.5f,
                                   rows[i]->track.getPosition().y + (kTrackH - kKnobH) * 0.5f});
    }
}

// 拖动音量滑条 → 写设置 + 立即应用到音频子系统
void SettingsState::applyVolumeFromMouse(int which, float mouseX) {
    VolumeRow& r = (which == 0) ? m_bgmRow : m_sfxRow;
    const float v = std::clamp((mouseX - r.track.getPosition().x) / kTrackW, 0.f, 1.f);
    GameSettings& gs = GameSettings::getInstance();
    if (which == 0) gs.setMusicVolume(v); else gs.setSfxVolume(v);
    applyAudioVolumes();
    refreshVolumeUi();
}

// 配色行：写数值文本 + 滑块位置。★ 只在进入页面 / 拖动时同步（不每帧重复 setText）
void SettingsState::refreshPaletteUi() {
    const GameSettings& gs = GameSettings::getInstance();
    for (int i = 0; i < 7; ++i) {
        PaletteRow& r = m_palette[i];
        char buf[32];
        if (i < 3) {
            std::snprintf(buf, sizeof(buf), "%d, %d, %d",
                          gs.uiColor(i, 0), gs.uiColor(i, 1), gs.uiColor(i, 2));
        } else {
            std::snprintf(buf, sizeof(buf), "%d", gs.uiAlpha(i - 3));
        }
        r.value.setText(buf);

        for (int c = 0; c < r.channels; ++c) {
            const float v = (i < 3) ? gs.uiColor(i, c) / 255.f : gs.uiAlpha(i - 3) / 255.f;
            const sf::Vector2f tp = r.track[c].getPosition();
            const float cx = tp.x + v * r.track[c].getSize().x;
            r.knob[c].setPosition(sf::Vector2f(cx - kPalKnobW * 0.5f,
                                               tp.y + (kPalBarH - kPalKnobH) * 0.5f));
        }
    }
}

// 拖动配色滑条 → 写设置（0..255）。★ 不应用到 Palette：重启后才生效
void SettingsState::applyPaletteFromMouse(int row, int ch, float mouseX) {
    const PaletteRow& r = m_palette[row];
    const float x0 = r.track[ch].getPosition().x;
    const float w  = r.track[ch].getSize().x;
    const int v = static_cast<int>(std::clamp((mouseX - x0) / w, 0.f, 1.f) * 255.f + 0.5f);
    GameSettings& gs = GameSettings::getInstance();
    if (row < 3) gs.setUiColor(row, ch, v);
    else         gs.setUiAlpha(row - 3, v);
    refreshPaletteUi();
}

void SettingsState::handleEvent(const sf::Event& event, sf::RenderWindow& window) {
    m_backButton.handleEvent(event, window);
    m_lookToggle.handleEvent(event, window);
    m_musicToggle.handleEvent(event, window);
    m_winModeToggle.handleEvent(event, window);

    const float mouseX = static_cast<float>(sf::Mouse::getPosition(window).x);

    if (const auto* mb = event.getIf<sf::Event::MouseButtonPressed>()) {
        if (mb->button == sf::Mouse::Button::Left) {
            const sf::Vector2f p(static_cast<float>(mb->position.x),
                                 static_cast<float>(mb->position.y));
            if (trackHit(m_track).contains(p)) {
                m_dragSlider = 0; applyStrengthFromMouse(mouseX);
            } else if (trackHit(m_bgmRow.track).contains(p)) {
                m_dragSlider = 1; applyVolumeFromMouse(0, mouseX);
            } else if (trackHit(m_sfxRow.track).contains(p)) {
                m_dragSlider = 2; applyVolumeFromMouse(1, mouseX);
            } else {
                // UI 配色滑条（7 行 × 各自通道）
                for (int i = 0; i < 7 && m_dragPalRow < 0; ++i) {
                    for (int c = 0; c < m_palette[i].channels; ++c) {
                        if (trackHit(m_palette[i].track[c]).contains(p)) {
                            m_dragPalRow = i; m_dragPalCh = c;
                            applyPaletteFromMouse(i, c, mouseX);
                            break;
                        }
                    }
                }
            }
        }
    }

    if (m_dragPalRow >= 0) {
        if (event.is<sf::Event::MouseMoved>()) {
            applyPaletteFromMouse(m_dragPalRow, m_dragPalCh, mouseX);
        } else if (const auto* mr = event.getIf<sf::Event::MouseButtonReleased>()) {
            if (mr->button == sf::Mouse::Button::Left) {
                m_dragPalRow = -1;
                GameSettings::getInstance().save();   // 松手才写盘（重启生效）
            }
        }
    }

    if (m_dragSlider >= 0) {
        if (event.is<sf::Event::MouseMoved>()) {
            if (m_dragSlider == 0) applyStrengthFromMouse(mouseX);
            else                   applyVolumeFromMouse(m_dragSlider - 1, mouseX);
        } else if (const auto* mr = event.getIf<sf::Event::MouseButtonReleased>()) {
            if (mr->button == sf::Mouse::Button::Left) {
                m_dragSlider = -1;
                GameSettings::getInstance().save();   // 松手才写盘
            }
        }
    }
}

void SettingsState::update(float deltaTime) {
    (void)deltaTime;
}

// ============================================================
// 渲染
// ============================================================

void SettingsState::render(sf::RenderWindow& window) {
    const sf::Vector2u sz = window.getSize();
    window.setView(sf::View(sf::FloatRect({0.f, 0.f},
                                          {static_cast<float>(sz.x), static_cast<float>(sz.y)})));

    refreshLookUi();      // 保证滑块/数值与设置同步
    refreshVolumeUi();

    window.draw(m_background);
    m_titleText.draw(window);

    m_lookLabel.draw(window);
    m_lookToggle.render(window);
    window.draw(m_track);
    window.draw(m_knob);
    m_lookValue.draw(window);

    m_musicLabel.draw(window);
    m_musicToggle.render(window);

    m_winModeLabel.draw(window);
    m_winModeToggle.render(window);

    // 音量行（BGM / 音效）
    for (VolumeRow* r : {&m_bgmRow, &m_sfxRow}) {
        r->label.draw(window);
        window.draw(r->track);
        window.draw(r->knob);
        r->value.draw(window);
    }

    // UI 配色区块
    m_paletteTitle.draw(window);
    for (int i = 0; i < 7; ++i) {
        PaletteRow& r = m_palette[i];
        r.label.draw(window);
        r.value.draw(window);
        for (int c = 0; c < r.channels; ++c) {
            window.draw(r.track[c]);
            window.draw(r.knob[c]);
            if (i < 3) r.cap[c].draw(window);
        }
    }

    m_backButton.render(window);

    m_mouseCrosshair.drawAt(window, 1.f);   // 自绘鼠标（OS 光标已隐藏）
}

// ============================================================
// 布局
// ============================================================

void SettingsState::layoutForWindow(const sf::RenderWindow& window) {
    const sf::Vector2u sz = window.getSize();
    const float w = static_cast<float>(sz.x);
    const float h = static_cast<float>(sz.y);

    m_background.setSize(sf::Vector2f(w, h));
    m_titleText.setPosition(sf::Vector2f(w / 2.f - 100.f, kTitleY));

    // 视野随动行：标签 / 开关 / 滑条 / 数值
    m_lookLabel.setPosition(sf::Vector2f(kLabelX, kRowY));
    m_lookToggle.setPosition(sf::Vector2f(kLabelX, kRowY + 50.f));
    m_track.setPosition(sf::Vector2f(kTrackX, kRowY + 62.f));
    m_lookValue.setPosition(sf::Vector2f(kValueX, kRowY + 50.f));

    // 背景音乐行：标签 + ON/OFF 开关（无滑条）
    m_musicLabel.setPosition(sf::Vector2f(kLabelX, kRow2Y));
    m_musicToggle.setPosition(sf::Vector2f(kLabelX, kRow2Y + 50.f));

    // 窗口模式行：标签 + 循环开关（占背景音乐行右侧空位）
    m_winModeLabel.setPosition(sf::Vector2f(kWinModeX, kRow2Y));
    m_winModeToggle.setPosition(sf::Vector2f(kWinModeX, kRow2Y + 50.f));

    // 音量行：标签 / 滑条 / 数值（与视野随动行同偏移）
    m_bgmRow.label.setPosition(sf::Vector2f(kLabelX, kVol1Y));
    m_bgmRow.track.setPosition(sf::Vector2f(kTrackX, kVol1Y + 62.f));
    m_bgmRow.value.setPosition(sf::Vector2f(kValueX, kVol1Y + 50.f));
    m_sfxRow.label.setPosition(sf::Vector2f(kLabelX, kVol2Y));
    m_sfxRow.track.setPosition(sf::Vector2f(kTrackX, kVol2Y + 62.f));
    m_sfxRow.value.setPosition(sf::Vector2f(kValueX, kVol2Y + 50.f));

    m_backButton.setPosition(sf::Vector2f(50.f, h - 80.f));
    m_backButton.setCallback([this]() {
        if (m_onBack) m_onBack();
    });

    // UI 配色区块：左列 3 基础色（每行 R/G/B 三根滑条），右列 4 档 alpha
    m_paletteTitle.setPosition(sf::Vector2f(kLabelX, kPalTitleY));
    for (int i = 0; i < 7; ++i) {
        PaletteRow& r = m_palette[i];
        if (i < 3) {
            const float y = kPalY0 + static_cast<float>(i) * kPalRowH;
            r.label.setPosition(sf::Vector2f(kLabelX, y));
            r.value.setPosition(sf::Vector2f(kPalValueX, y));
            for (int c = 0; c < 3; ++c) {
                const float x = kPalTrackX0 + static_cast<float>(c) * (kPalTrackW + kPalTrackGap);
                r.track[c].setSize(sf::Vector2f(kPalTrackW, kPalBarH));
                r.track[c].setPosition(sf::Vector2f(x, y + kPalBarDY));
                r.cap[c].setPosition(sf::Vector2f(x + kPalTrackW * 0.5f - 6.f, y + kPalCapDY));
            }
        } else {
            const float y = kPalY0 + static_cast<float>(i - 3) * kPalAlphaRowH;
            r.label.setPosition(sf::Vector2f(kPalAlphaX, y));
            r.value.setPosition(sf::Vector2f(kPalAlphaValX, y));
            r.track[0].setSize(sf::Vector2f(kPalAlphaTrW, kPalBarH));
            r.track[0].setPosition(sf::Vector2f(kPalAlphaTrX, y + kPalBarDY));
        }
    }

    refreshLookUi();
    refreshMusicUi();
    refreshWindowModeUi();
    refreshVolumeUi();
    refreshPaletteUi();
}
