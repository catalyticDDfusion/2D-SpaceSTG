#pragma once
#include "Page.h"
#include "MenuList.h"
#include "Widget.h"
#include "../world/aimBox.h"
#include <functional>

// ============================================================
// EditorMenuPage — 编辑器选择页（舰船编辑 / 模块编辑）
// ============================================================
class EditorMenuPage : public Page {
public:
    EditorMenuPage();

    void handleEvent(const sf::Event& event, sf::RenderWindow& window) override;
    void update(float deltaTime) override;
    void render(sf::RenderWindow& window) override;
    void onEnter() override;
    void onExit() override;

    void setOnShip(std::function<void()> callback);
    void setOnModule(std::function<void()> callback);
    void setOnBack(std::function<void()> callback);

    void layoutForWindow(const sf::RenderWindow& window);

private:
    MenuList     m_menu;
    TextRender   m_title;
    TextRender   m_subtitle;
    TextRender   m_hint;
    MouseCrosshair mouseCrosshair; // 鼠标指示

    std::function<void()> onShip;
    std::function<void()> onModule;
    std::function<void()> onBack;
};
