#pragma once
#include "Page.h"
#include "Widget.h"
#include "../world/aimBox.h"
#include "layout/PauseLayout.h"
#include <SFML/Graphics.hpp>
#include <functional>
#include <string>
#include <vector>

// ============================================================
// PausePage — 暂停浮层
// ============================================================
// 全屏灰色遮罩 + 角落 45° 斜切楔形（分层），选项沿切边平行排布（文字随斜切倾斜）。
// 鼠标悬停 / 键盘 ↑↓ 选择，点击 / Enter / Space 确认。
// 对外 API 与旧版一致（setOnResume / setOnReturnToMenu / layoutForWindow）。
// ============================================================
class PausePage : public Page {
public:
    PausePage();

    void handleEvent(const sf::Event& event, sf::RenderWindow& window) override;
    void update(float deltaTime) override;
    void render(sf::RenderWindow& window) override;
    void onEnter() override;
    void onExit() override;

    // 回调设置接口
    void setOnResume(std::function<void()> callback);
    void setOnReturnToMenu(std::function<void()> callback);

    // 根据窗口大小重新布局
    void layoutForWindow(const sf::RenderWindow& window);

private:
    struct Item {
        std::string label;
        std::function<void()> onActivate;
    };

    void activate(int index);
    void step(int delta);
    sf::Vector2f itemPosition(int i) const;
    int  hitTest(const sf::Vector2i& pixel) const;

    std::vector<Item> m_items;
    int m_selected = 0;

    sf::RectangleShape m_grayOverlay;   // 全屏发灰
    sf::ConvexShape m_wedgeOuter;       // 斜切楔形：外层（描边）
    sf::ConvexShape m_wedgeInner;       // 斜切楔形：内层（主体）
    MouseCrosshair m_mouseCrosshair;

    sf::Vector2f m_itemAnchor{0.f, 0.f};  // 选项排布基准点（切边内侧）
    float m_bandAngleDeg = -45.f;         // 斜切角（layout 时按角落确定）
    const sf::RenderWindow* m_window = nullptr;
    sf::Text m_text;                      // 复用渲染选项

    bool m_upHeld = false, m_downHeld = false, m_enterHeld = false;

    std::function<void()> onResume;
    std::function<void()> onReturnToMenu;
};
