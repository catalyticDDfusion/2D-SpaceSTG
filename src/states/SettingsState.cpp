#include "SettingsState.h"
#include "UiTheme.h"
#include "GameSettings.h"
#include "../world/music.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {
constexpr float kPanelWMax   = 960.f;
constexpr float kPanelHMax   = 780.f;
constexpr float kPad         = 48.f;
constexpr float kSliderX     = 430.f;   // 滑条轨道相对面板左缘
constexpr float kSliderW     = 300.f;
constexpr float kValueX      = 748.f;   // 数值相对面板左缘
constexpr float kTrackHitPad = 14.f;
constexpr float kLookToggleX = 300.f;   // 视野随动开关相对面板左缘

unsigned textWidth(const TextRender& t) {
    return static_cast<unsigned>(t.getLocalBounds().size.x);
}
} // namespace

SettingsState::SettingsState()
{
    m_title.setText("SETTINGS");
    m_title.setCharacterSize(46);
    m_title.setLetterSpacing(1.08f);
    m_title.setColor(UiTheme::paper(240));

    m_kicker.setText("SPACE STG   /   CONFIGURATION");
    m_kicker.setCharacterSize(10);
    m_kicker.setLetterSpacing(2.0f);
    m_kicker.setColor(UiTheme::paper(100));

    m_sectionDisplay.setText("DISPLAY");
    m_sectionAudio.setText("AUDIO");
    m_sectionControls.setText("CONTROLS");
    for (TextRender* t : {&m_sectionDisplay, &m_sectionAudio, &m_sectionControls}) {
        t->setCharacterSize(10);
        t->setLetterSpacing(2.1f);
        t->setColor(UiTheme::paper(104));
    }

    m_controlsHint.setText(
        "Q / E  TURN      W  THRUST      Z / X  THROTTLE      SHIFT / CTRL  AFTERBURNER\n"
        "LMB  FIRE      C / V  MISSILES      SPACE  DETONATE      ESC  PAUSE");
    m_controlsHint.setCharacterSize(13);
    m_controlsHint.setLetterSpacing(1.15f);
    m_controlsHint.setLineSpacing(1.7f);
    m_controlsHint.setColor(UiTheme::paper(138));

    m_hint.setText("ESC   BACK");
    m_hint.setCharacterSize(11);
    m_hint.setLetterSpacing(1.4f);
    m_hint.setColor(UiTheme::paper(88));

    m_winLabel.setText("WINDOW MODE");
    m_winNote.setText("RESTART REQUIRED");
    m_lookLabel.setText("CAMERA LOOK-AHEAD");
    m_musicLabel.setText("BACKGROUND MUSIC");
    m_bgmLabel.setText("MUSIC VOLUME");
    m_sfxLabel.setText("SOUND EFFECTS VOLUME");
    for (TextRender* t : {&m_winLabel, &m_lookLabel, &m_musicLabel, &m_bgmLabel, &m_sfxLabel}) {
        t->setCharacterSize(18);
        t->setLetterSpacing(1.12f);
        t->setColor(UiTheme::paper(200));
    }
    m_winNote.setCharacterSize(9);
    m_winNote.setLetterSpacing(1.8f);
    m_winNote.setColor(UiTheme::paper(85));

    // ── 幽灵按钮 ──
    m_backButton.setText("Back");
    m_backButton.setSize(sf::Vector2f(120.f, 40.f));
    m_backButton.setGhost(true);

    m_winModeToggle.setSize(sf::Vector2f(190.f, 34.f));
    m_winModeToggle.setGhost(true);
    m_winModeToggle.setCallback([this]() {
        GameSettings& gs = GameSettings::getInstance();
        const bool bordered = (gs.windowMode() == GameSettings::WindowMode::BorderedMaximized);
        gs.setWindowMode(bordered ? GameSettings::WindowMode::Borderless
                                  : GameSettings::WindowMode::BorderedMaximized);
        gs.save();
        refreshWindowModeUi();
    });

    m_lookToggle.setSize(sf::Vector2f(100.f, 34.f));
    m_lookToggle.setGhost(true);
    m_lookToggle.setCallback([this]() {
        GameSettings& gs = GameSettings::getInstance();
        gs.setCameraLookAheadEnabled(!gs.cameraLookAheadEnabled());
        gs.save();
        refreshLookUi();
    });

    m_musicToggle.setSize(sf::Vector2f(100.f, 34.f));
    m_musicToggle.setGhost(true);
    m_musicToggle.setCallback([this]() {
        GameSettings& gs = GameSettings::getInstance();
        gs.setMusicEnabled(!gs.musicEnabled());
        MusicPlayer::getInstance().setEnabled(gs.musicEnabled());
        gs.save();
        refreshMusicUi();
    });

    // ── 三条滑条：视野强度 / 音乐音量 / 音效音量 ──
    m_lookRow.id = 0;
    m_bgmRow.id = 1;
    m_sfxRow.id = 2;
    for (SliderRow* r : {&m_lookRow, &m_bgmRow, &m_sfxRow}) {
        r->track.setSize({kSliderW, 1.f});
        r->track.setFillColor(UiTheme::paper(58));
        r->fill.setSize({0.f, 1.f});
        r->fill.setFillColor(UiTheme::paper(214));
        r->knob.setSize({3.f, 16.f});
        r->knob.setFillColor(UiTheme::paper(248));
        r->value.setCharacterSize(15);
        r->value.setLetterSpacing(1.0f);
        r->value.setColor(UiTheme::paper(176));
    }
}

void SettingsState::onEnter() {
    refreshLookUi();
    refreshMusicUi();
    refreshWindowModeUi();
    refreshVolumeUi();
}

void SettingsState::onExit() {
}

// ============================================================
// 数值 ↔ 滑条
// ============================================================

sf::FloatRect SettingsState::trackHit(const sf::RectangleShape& track) const {
    const sf::Vector2f p = track.getPosition();
    const sf::Vector2f s = track.getSize();
    return sf::FloatRect({p.x, p.y - kTrackHitPad}, {s.x, s.y + kTrackHitPad * 2.f});
}

void SettingsState::applyStrengthFromMouse(float mouseX) {
    const float x0 = m_lookRow.track.getPosition().x;
    const float v  = std::clamp((mouseX - x0) / kSliderW, 0.f, 1.f);
    GameSettings::getInstance().setCameraLookAheadStrength(v);
    refreshLookUi();
}

void SettingsState::applyVolumeFromMouse(int which, float mouseX) {
    const SliderRow& row = (which == 0) ? m_bgmRow : m_sfxRow;
    const float x0 = row.track.getPosition().x;
    const float v  = std::clamp((mouseX - x0) / kSliderW, 0.f, 1.f);
    GameSettings& gs = GameSettings::getInstance();
    if (which == 0) gs.setMusicVolume(v); else gs.setSfxVolume(v);
    applyAudioVolumes();
    refreshVolumeUi();
}

void SettingsState::applySliderFromMouse(int which, float mouseX) {
    if (which == 0) applyStrengthFromMouse(mouseX);
    else            applyVolumeFromMouse(which - 1, mouseX);
}

// 同步开关文本与三条滑条的位置 / 数值
void SettingsState::refreshLookUi() {
    const GameSettings& gs = GameSettings::getInstance();
    m_lookToggle.setText(gs.cameraLookAheadEnabled() ? "ON" : "OFF");

    const float v = gs.cameraLookAheadStrength();
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%d%%", static_cast<int>(v * 100.f + 0.5f));

    const sf::Vector2f tp = m_lookRow.track.getPosition();
    m_lookRow.fill.setSize({std::max(1.f, kSliderW * v), 1.f});
    m_lookRow.fill.setPosition(tp);
    m_lookRow.knob.setPosition({tp.x + kSliderW * v - 1.5f, tp.y - 8.f});
    m_lookRow.value.setText(buf);
}

void SettingsState::refreshMusicUi() {
    m_musicToggle.setText(GameSettings::getInstance().musicEnabled() ? "ON" : "OFF");
}

void SettingsState::refreshWindowModeUi() {
    const bool bordered = (GameSettings::getInstance().windowMode()
                           == GameSettings::WindowMode::BorderedMaximized);
    m_winModeToggle.setText(bordered ? "MAXIMIZED" : "BORDERLESS");
}

void SettingsState::refreshVolumeUi() {
    const GameSettings& gs = GameSettings::getInstance();
    const float vals[2] = {gs.musicVolume(), gs.sfxVolume()};
    SliderRow* rows[2] = {&m_bgmRow, &m_sfxRow};
    for (int i = 0; i < 2; ++i) {
        char buf[16];
        std::snprintf(buf, sizeof(buf), "%d%%", static_cast<int>(vals[i] * 100.f + 0.5f));
        rows[i]->value.setText(buf);
        const sf::Vector2f tp = rows[i]->track.getPosition();
        rows[i]->fill.setSize({std::max(1.f, kSliderW * vals[i]), 1.f});
        rows[i]->fill.setPosition(tp);
        rows[i]->knob.setPosition({tp.x + kSliderW * vals[i] - 1.5f, tp.y - 8.f});
    }
}

// ============================================================
// 事件
// ============================================================

void SettingsState::handleEvent(const sf::Event& event, sf::RenderWindow& window) {
    if (event.is<sf::Event::Resized>()) {
        layoutForWindow(window);
        return;
    }

    // Esc = Back（与 Back 按钮同一路径）
    if (event.is<sf::Event::KeyPressed>()) {
        const auto& key = event.getIf<sf::Event::KeyPressed>();
        if (key->code == sf::Keyboard::Key::Escape) {
            if (m_onBack) m_onBack();
            return;
        }
    }

    m_backButton.handleEvent(event, window);
    m_winModeToggle.handleEvent(event, window);
    m_lookToggle.handleEvent(event, window);
    m_musicToggle.handleEvent(event, window);

    const sf::Vector2f mouse = window.mapPixelToCoords(sf::Mouse::getPosition(window));

    if (const auto* mb = event.getIf<sf::Event::MouseButtonPressed>()) {
        if (mb->button == sf::Mouse::Button::Left) {
            const SliderRow* rows[3] = {&m_lookRow, &m_bgmRow, &m_sfxRow};
            for (int i = 0; i < 3 && m_dragSlider < 0; ++i) {
                if (trackHit(rows[i]->track).contains(mouse)) {
                    m_dragSlider = i;
                    applySliderFromMouse(i, mouse.x);
                    break;
                }
            }
        }
    }

    if (m_dragSlider >= 0) {
        if (event.is<sf::Event::MouseMoved>()) {
            applySliderFromMouse(m_dragSlider, mouse.x);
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
    window.setView(UiTheme::canvasView(window));

    // 先把三条滑条同步到当前设置（拖动时已即时写过，这里只做兜底）
    refreshLookUi();
    refreshVolumeUi();

    window.draw(m_overlay);
    const sf::FloatRect& r = m_panelRect;
    UiTheme::drawPanel(window, r, sf::Color(9, 10, 13, 240), UiTheme::paper(50), 1.f);
    UiTheme::drawVLine(window, r.position.x + 1.f, r.position.y, r.position.y + r.size.y,
                       UiTheme::paper(204), 2.f);

    m_kicker.draw(window);
    m_title.draw(window);
    UiTheme::drawHLine(window, r.position.x + kPad, r.position.x + r.size.x - kPad,
                       r.position.y + 112.f, UiTheme::paper(38), 1.f);

    // DISPLAY
    const float dispY = r.position.y + 138.f;
    m_sectionDisplay.setLeftCentered({r.position.x + kPad, dispY});
    m_sectionDisplay.draw(window);
    UiTheme::drawHLine(window, r.position.x + kPad + 96.f,
                       r.position.x + r.size.x - kPad, dispY, UiTheme::paper(22), 1.f);

    m_winLabel.draw(window);
    m_winNote.setLeftCentered({r.position.x + r.size.x - kPad - 190.f - 180.f,
                               m_winModeToggle.getPosition().y + 17.f});
    m_winNote.draw(window);
    m_winModeToggle.render(window);

    m_lookLabel.draw(window);
    m_lookToggle.render(window);
    window.draw(m_lookRow.track);
    window.draw(m_lookRow.fill);
    window.draw(m_lookRow.knob);
    m_lookRow.value.draw(window);

    // AUDIO
    const float audioY = r.position.y + 340.f;
    m_sectionAudio.setLeftCentered({r.position.x + kPad, audioY});
    m_sectionAudio.draw(window);
    UiTheme::drawHLine(window, r.position.x + kPad + 66.f,
                       r.position.x + r.size.x - kPad, audioY, UiTheme::paper(22), 1.f);

    m_musicLabel.draw(window);
    m_musicToggle.render(window);

    for (SliderRow* row : {&m_bgmRow, &m_sfxRow}) {
        window.draw(row->track);
        window.draw(row->fill);
        window.draw(row->knob);
        row->value.draw(window);
    }
    m_bgmLabel.draw(window);
    m_sfxLabel.draw(window);

    // CONTROLS：参考键位（两行，填住卡片下半部，避免大面积空白）
    const float ctrlY = r.position.y + 610.f;
    m_sectionControls.setLeftCentered({r.position.x + kPad, ctrlY});
    m_sectionControls.draw(window);
    UiTheme::drawHLine(window, r.position.x + kPad + 96.f,
                       r.position.x + r.size.x - kPad, ctrlY, UiTheme::paper(22), 1.f);
    m_controlsHint.setPosition({r.position.x + kPad, ctrlY + 26.f});
    m_controlsHint.draw(window);

    m_backButton.render(window);
    m_hint.setLeftCentered({r.position.x + r.size.x - kPad - textWidth(m_hint),
                            r.position.y + r.size.y - 42.f});
    m_hint.draw(window);

    m_mouseCrosshair.drawAt(window, 1.f);
}

// ============================================================
// 布局
// ============================================================

void SettingsState::layoutForWindow(const sf::RenderWindow& window) {
    const sf::Vector2f sz = UiTheme::canvasSize(window);
    const float w = sz.x;
    const float h = sz.y;

    m_overlay.setSize({w, h});
    m_overlay.setPosition({0.f, 0.f});
    m_overlay.setFillColor(sf::Color(0, 0, 0, 204));

    const float pw = std::min(kPanelWMax, w - 120.f);
    const float ph = std::min(kPanelHMax, h - 96.f);
    m_panelRect = sf::FloatRect({(w - pw) * 0.5f, (h - ph) * 0.5f}, {pw, ph});

    const float px = m_panelRect.position.x;
    const float py = m_panelRect.position.y;

    m_kicker.setLeftCentered({px + kPad, py + 40.f});
    m_title.setLeftCentered({px + kPad, py + 78.f});

    // DISPLAY 行
    const float rowWin  = py + 190.f;
    const float rowLook = py + 262.f;
    m_winLabel.setLeftCentered({px + kPad, rowWin});
    m_winModeToggle.setPosition({px + pw - kPad - 190.f, rowWin - 17.f});
    m_winNote.setLeftCentered({px + pw - kPad - 190.f - 16.f -
                                   static_cast<float>(m_winNote.getLocalBounds().size.x),
                               rowWin});

    m_lookLabel.setLeftCentered({px + kPad, rowLook});
    m_lookToggle.setPosition({px + kLookToggleX, rowLook - 17.f});
    m_lookRow.track.setPosition({px + kSliderX, rowLook});
    m_lookRow.value.setLeftCentered({px + kValueX, rowLook});

    // AUDIO 行
    const float rowMusic = py + 392.f;
    const float rowBgm   = py + 466.f;
    const float rowSfx   = py + 538.f;
    m_musicLabel.setLeftCentered({px + kPad, rowMusic});
    m_musicToggle.setPosition({px + pw - kPad - 100.f, rowMusic - 17.f});

    m_bgmLabel.setLeftCentered({px + kPad, rowBgm});
    m_bgmRow.track.setPosition({px + kSliderX, rowBgm});
    m_bgmRow.value.setLeftCentered({px + kValueX, rowBgm});

    m_sfxLabel.setLeftCentered({px + kPad, rowSfx});
    m_sfxRow.track.setPosition({px + kSliderX, rowSfx});
    m_sfxRow.value.setLeftCentered({px + kValueX, rowSfx});

    m_backButton.setPosition({px + kPad, py + ph - 66.f});
    m_backButton.setCallback([this]() { if (m_onBack) m_onBack(); });

    refreshLookUi();
    refreshMusicUi();
    refreshWindowModeUi();
    refreshVolumeUi();
}
