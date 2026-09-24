#pragma once
#include "IGameState.h"
#include "Widget.h"
#include "../world/aimBox.h"   // MouseCrosshair（OS 光标隐藏，需自绘）
#include <functional>

// ============================================================
// SettingsState — 设置页面
// ============================================================
// 透明浮层，覆盖在进入前的页面上。当前设置项：
//   1) 视野随动偏移（相机 look-ahead）：ON/OFF 开关 + 强度滑条（0~100%）
//   2) 背景音乐总开关（Background Music）：ON/OFF 开关（关闭后重启仍保持）
// 页面自身自绘鼠标准星（OS 光标已隐藏）。
// 设置值经 GameSettings 单例读写，滑条松手 / 开关点击时存盘。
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
    void refreshLookUi();                        // 同步开关文本/数值/滑块位置
    void refreshMusicUi();                       // 同步背景音乐开关文本
    void applyStrengthFromMouse(float mouseX);   // 滑条拖动 → 改强度
    sf::FloatRect trackHit() const;              // 滑条命中区（上下加宽便于点击）

    TextRender m_titleText;
    Button   m_backButton;
    sf::RectangleShape m_background;

    // ── 视野随动设置 ──
    TextRender m_lookLabel;             // "Camera Look-ahead"
    Button   m_lookToggle;              // ON/OFF 开关
    sf::RectangleShape m_track;         // 滑条轨道
    sf::RectangleShape m_knob;          // 滑块
    TextRender m_lookValue;             // 强度百分比
    bool m_draggingKnob = false;

    // ── 背景音乐设置 ──
    TextRender m_musicLabel;            // "Background Music"
    Button   m_musicToggle;             // ON/OFF 开关

    MouseCrosshair m_mouseCrosshair;    // 自绘鼠标
    std::function<void()> m_onBack;
};
