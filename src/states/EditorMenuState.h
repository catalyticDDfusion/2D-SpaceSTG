#pragma once
#include "IGameState.h"
#include "../ui/EditorMenuPage.h"
#include <functional>

// ============================================================
// EditorMenuState — 编辑器选择状态（主页 → 编辑器 → 舰船 / 模块）
// ============================================================
// 包装 EditorMenuPage，通过回调驱动 StateMachine：
//   - Ship Editor   → onShip（由 Game 接去 push 舰船编辑器）
//   - Module Editor → onModule（由 Game 接去 push 模块编辑器）
//   - Return / Esc  → onBack（pop 回主页）
// ============================================================

class EditorMenuState : public IGameState {
public:
    EditorMenuState();

    void handleEvent(const sf::Event& event, sf::RenderWindow& window) override;
    void update(float deltaTime) override;
    void render(sf::RenderWindow& window) override;
    void onEnter() override;
    void onExit() override;

    // ---- 回调设置 ----
    void setOnShip(std::function<void()> cb) { m_page.setOnShip(std::move(cb)); }
    void setOnModule(std::function<void()> cb) { m_page.setOnModule(std::move(cb)); }
    void setOnBack(std::function<void()> cb);

    void setWindow(sf::RenderWindow* w) { m_window = w; }

private:
    EditorMenuPage m_page;
    sf::RenderWindow* m_window = nullptr;

    std::function<void()> m_onBack;
};
