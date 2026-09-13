#include "SettingsState.h"
#include "Utility.h"
#include "GameSettings.h"
#include <algorithm>
#include <cstdio>

// ============================================================
// 布局常量（页面内私有；改设置页排版只动这里）
// ============================================================
namespace {
constexpr float kTitleY      = 100.f;   // 标题 y
constexpr float kRowY        = 300.f;   // 首个设置行 y
constexpr float kLabelX      = 300.f;   // 设置项标签 x
constexpr float kToggleW     = 120.f;
constexpr float kToggleH     = 44.f;
constexpr float kTrackX      = 500.f;   // 滑条轨道 x
constexpr float kTrackW      = 400.f;
constexpr float kTrackH      = 14.f;
constexpr float kKnobW       = 16.f;
constexpr float kKnobH       = 28.f;
constexpr float kValueX      = 940.f;   // 强度文本 x
constexpr float kHitPadY     = 12.f;    // 滑条命中区上下加宽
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
    m_knob.setFillColor(sf::Color(120, 200, 255, 255));

    m_lookValue.setCharacterSize(24);
    m_lookValue.setColor(sf::Color::White);

    // 开关：切换启用状态并立即存盘
    m_lookToggle.setCallback([this]() {
        GameSettings& gs = GameSettings::getInstance();
        gs.setCameraLookAheadEnabled(!gs.cameraLookAheadEnabled());
        gs.save();
        refreshLookUi();
    });
}

void SettingsState::onEnter() {
    refreshLookUi();
}

void SettingsState::onExit() {
}

// ============================================================
// 滑条几何 / 交互
// ============================================================

sf::FloatRect SettingsState::trackHit() const {
    const sf::Vector2f p = m_track.getPosition();
    const sf::Vector2f s = m_track.getSize();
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

void SettingsState::handleEvent(const sf::Event& event, sf::RenderWindow& window) {
    m_backButton.handleEvent(event, window);
    m_lookToggle.handleEvent(event, window);

    const float mouseX = static_cast<float>(sf::Mouse::getPosition(window).x);

    if (const auto* mb = event.getIf<sf::Event::MouseButtonPressed>()) {
        if (mb->button == sf::Mouse::Button::Left &&
            trackHit().contains(sf::Vector2f(static_cast<float>(mb->position.x),
                                             static_cast<float>(mb->position.y)))) {
            m_draggingKnob = true;
            applyStrengthFromMouse(mouseX);
        }
    }

    if (m_draggingKnob) {
        if (event.is<sf::Event::MouseMoved>()) {
            applyStrengthFromMouse(mouseX);
        } else if (const auto* mr = event.getIf<sf::Event::MouseButtonReleased>()) {
            if (mr->button == sf::Mouse::Button::Left) {
                m_draggingKnob = false;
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

    refreshLookUi();   // 保证滑块/数值与设置同步

    window.draw(m_background);
    m_titleText.draw(window);

    m_lookLabel.draw(window);
    m_lookToggle.render(window);
    window.draw(m_track);
    window.draw(m_knob);
    m_lookValue.draw(window);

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

    m_backButton.setPosition(sf::Vector2f(50.f, h - 80.f));
    m_backButton.setCallback([this]() {
        if (m_onBack) m_onBack();
    });

    refreshLookUi();
}
