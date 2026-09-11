#pragma once
#include "IGameState.h"
#include "../ui/LevelSelectPage.h"
#include <functional>

// ============================================================
// LevelSelectState — 关卡选择状态
// ============================================================
// 包装 LevelSelectPage，通过回调驱动 StateMachine：
//   - 选中关卡 → onSelectLevel(levelId)（由 Game 接去 push 简报）
//   - Return 按钮 / Esc → onBack（pop 回主菜单）
// ============================================================

class LevelSelectState : public IGameState {
public:
    LevelSelectState();

    void handleEvent(const sf::Event& event, sf::RenderWindow& window) override;
    void update(float deltaTime) override;
    void render(sf::RenderWindow& window) override;
    void onEnter() override;
    void onExit() override;

    // ---- 回调设置 ----
    void setOnSelectLevel(std::function<void(int)> cb) { m_page.setOnSelectLevel(std::move(cb)); }
    void setOnBack(std::function<void()> cb);

    void setWindow(sf::RenderWindow* w) { m_window = w; }

private:
    LevelSelectPage m_page;
    sf::RenderWindow* m_window = nullptr;

    std::function<void()> m_onBack;
};
