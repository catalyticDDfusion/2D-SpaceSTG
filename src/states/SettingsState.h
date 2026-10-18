#pragma once
#include "IGameState.h"
#include "Widget.h"
#include "../world/aimBox.h"   // MouseCrosshair（OS 光标隐藏，需自绘）
#include <SFML/Graphics.hpp>
#include <functional>

// ============================================================
// SettingsState — 设置页面（2026-10 单色重做）
// ============================================================
// 透明浮层 + 居中设置卡：
//   DISPLAY  窗口模式 / 视野随动（开关 + 强度）
//   AUDIO    背景音乐开关 / 音乐音量 / 音效音量
// 触控即生效并存盘；窗口模式重启生效（行尾有 RESTART 提示）。
// 旧 UI Palette 调试区块已移除：当前配色是固定的单色设计语言。
// ============================================================
class SettingsState : public IGameState {
public:
    SettingsState();

    void handleEvent(const sf::Event& event, sf::RenderWindow& window) override;
    void update(float deltaTime) override;
    void render(sf::RenderWindow& window) override;
    void onEnter() override;
    void onExit() override;

    // 透明状态：覆盖在下层之上，下层继续渲染（back 时 pop 恢复）
    bool isTransparent() const override { return true; }

    void setOnBack(std::function<void()> cb) { m_onBack = std::move(cb); }
    void layoutForWindow(const sf::RenderWindow& window);

private:
    // 一行「滑条」：轨道 + 已填充段 + 滑块 + 数值（标签由行外统一画）
    struct SliderRow {
        sf::RectangleShape track;
        sf::RectangleShape fill;
        sf::RectangleShape knob;
        TextRender         value;
        int                id = 0;   // 0 = 视野强度，1 = 音乐，2 = 音效
    };

    void refreshLookUi();
    void refreshMusicUi();
    void refreshWindowModeUi();
    void refreshVolumeUi();
    void applyStrengthFromMouse(float mouseX);
    void applyVolumeFromMouse(int which, float mouseX);
    void applySliderFromMouse(int which, float mouseX);
    sf::FloatRect trackHit(const sf::RectangleShape& track) const;
    float rowValue(int which) const;   // 0..1

    TextRender m_title;
    TextRender m_kicker;
    TextRender m_sectionDisplay;
    TextRender m_sectionAudio;
    TextRender m_sectionControls;
    TextRender m_controlsHint;
    TextRender m_hint;

    TextRender m_winLabel;
    TextRender m_winNote;
    TextRender m_lookLabel;
    TextRender m_musicLabel;
    TextRender m_bgmLabel;
    TextRender m_sfxLabel;

    Button m_backButton;
    Button m_winModeToggle;
    Button m_lookToggle;
    Button m_musicToggle;

    SliderRow m_lookRow;
    SliderRow m_bgmRow;
    SliderRow m_sfxRow;

    sf::RectangleShape m_overlay;
    sf::FloatRect m_panelRect;
    int m_dragSlider = -1;

    MouseCrosshair m_mouseCrosshair;    // 自绘鼠标
    std::function<void()> m_onBack;
};
