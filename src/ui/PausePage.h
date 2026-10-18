#pragma once
#include "Page.h"
#include "Widget.h"
#include "MenuList.h"
#include "../world/aimBox.h"
#include <SFML/Graphics.hpp>
#include <functional>

// ============================================================
// PausePage — 暂停浮层（2026-10 单色重做）
// ============================================================
// 全屏压暗 + 居中暂停卡（PAUSED / Resume / Return to Menu）。
// 进入：遮罩淡入 + 卡片下沉 24px 缓出；退出：反向播放，动画结束后才执行回调
// （所以 Esc / 点击 Resume 都不会立刻 pop，而是先播完退出动画）。
// ============================================================
class PausePage : public Page {
public:
    PausePage();

    void handleEvent(const sf::Event& event, sf::RenderWindow& window) override;
    void update(float deltaTime) override;
    void render(sf::RenderWindow& window) override;
    void onEnter() override;
    void onExit() override;

    void setOnResume(std::function<void()> callback);
    void setOnReturnToMenu(std::function<void()> callback);

    // 外部触发"恢复"（如 Esc）：走与点击 Resume 相同的平滑退出流程
    void requestResume();

    void layoutForWindow(const sf::RenderWindow& window);

private:
    void beginExit(std::function<void()> action);
    void drawPanel(sf::RenderWindow& window);

    MenuList m_menu;
    TextRender m_title;
    TextRender m_subtitle;
    TextRender m_hint;
    MouseCrosshair m_mouseCrosshair;

    sf::RectangleShape m_overlay;
    sf::FloatRect m_panelRect;
    std::uint8_t m_overlayAlpha = 0;

    float m_introT = 0.f;            // 0→1 进入动画
    bool  m_outro = false;           // 正在退出
    float m_outroT = 0.f;            // 0→1 退出动画
    std::function<void()> m_pendingAction;

    std::function<void()> onResume;
    std::function<void()> onReturnToMenu;
};
