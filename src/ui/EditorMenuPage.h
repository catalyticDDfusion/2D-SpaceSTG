#pragma once
#include "Page.h"
#include "MenuList.h"
#include "Widget.h"
#include "../world/aimBox.h"
#include <functional>

// ============================================================
// EditorMenuPage — 编辑器选择页（舰船编辑 / 模块编辑）
// ============================================================
// 与主菜单 / 选关共用同一套单色索引语言：左标题 + 垂直菜单 + 右下角提示。
// 层级：主页 → 编辑器（本页）→ 舰船 / 模块。
// ============================================================
class EditorMenuPage : public Page {
public:
    EditorMenuPage();

    void handleEvent(const sf::Event& event, sf::RenderWindow& window) override;
    void update(float deltaTime) override;
    void render(sf::RenderWindow& window) override;
    void onEnter() override;
    void onExit() override;

    // 回调设置接口：进入舰船编辑器 / 模块编辑器 / 返回主页
    void setOnShip(std::function<void()> callback);
    void setOnModule(std::function<void()> callback);
    void setOnBack(std::function<void()> callback);

    // 根据窗口大小重新布局元素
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
