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
//   3) 窗口模式（Window Mode）：无边框全屏 / 边框全屏（重启生效）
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
    // 一行「标签 + 滑条 + 数值」（音量用）
    struct VolumeRow {
        TextRender         label;
        TextRender         value;
        sf::RectangleShape track;
        sf::RectangleShape knob;
    };

    // 一行 UI 配色：标签 + 每通道一根滑条 + 数值（色行 3 通道，alpha 行只用第 0 根）
    struct PaletteRow {
        TextRender         label;
        TextRender         value;
        TextRender         cap[3];             // 通道小标 R/G/B（alpha 行不用）
        sf::RectangleShape track[3];
        sf::RectangleShape knob[3];
        int                channels = 3;
    };

    void refreshLookUi();                        // 同步开关文本/数值/滑块位置
    void refreshMusicUi();                       // 同步背景音乐开关文本
    void refreshWindowModeUi();                  // 同步窗口模式开关文本
    void refreshVolumeUi();                      // 同步两行音量（数值 + 滑块位置）
    void refreshPaletteUi();                     // 同步 7 行配色（数值 + 滑块位置）
    void applyStrengthFromMouse(float mouseX);   // 滑条拖动 → 改强度
    void applyVolumeFromMouse(int which, float mouseX);  // which: 0 = BGM，1 = SFX
    void applyPaletteFromMouse(int row, int ch, float mouseX);  // 配色滑条拖动
    sf::FloatRect trackHit(const sf::RectangleShape& track) const;  // 滑条命中区（上下加宽）

    TextRender m_titleText;
    Button   m_backButton;
    sf::RectangleShape m_background;

    // ── 视野随动设置 ──
    TextRender m_lookLabel;             // "Camera Look-ahead"
    Button   m_lookToggle;              // ON/OFF 开关
    sf::RectangleShape m_track;         // 滑条轨道
    sf::RectangleShape m_knob;          // 滑块
    TextRender m_lookValue;             // 强度百分比

    // ── 背景音乐设置 ──
    TextRender m_musicLabel;            // "Background Music"
    Button   m_musicToggle;             // ON/OFF 开关

    // ── 窗口模式（重启生效）──
    TextRender m_winModeLabel;          // "Window Mode"
    Button   m_winModeToggle;           // Borderless / Maximized

    // ── 音量（BGM / 音效）：标签 + 滑条 + 数值 ──
    VolumeRow m_bgmRow, m_sfxRow;

    // ── UI 配色（重启生效）：0..2 = 基础色，3..6 = alpha 四档 ──
    TextRender  m_paletteTitle;
    PaletteRow  m_palette[7];
    int         m_dragPalRow = -1;   // 正在拖的配色行（−1 无）
    int         m_dragPalCh  = 0;    // 正在拖的通道

    // 正在拖动的滑条：−1 无；0 = 视野强度；1 = BGM 音量；2 = SFX 音量
    int m_dragSlider = -1;

    MouseCrosshair m_mouseCrosshair;    // 自绘鼠标
    std::function<void()> m_onBack;
};
