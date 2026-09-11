#pragma once
#include "IGameState.h"
#include "../ui/BriefingPage.h"
#include <functional>

// ============================================================
// BriefingState — 任务简报状态
// ============================================================
// 包装 BriefingPage，通过回调驱动 StateMachine：
//   - Launch → onStart（由 Game 接去清栈进入 PlayingState）
//   - Return 按钮 / Esc → onBack（pop 回关卡选择）
// 构造时接收所选中关卡序号（仅用于显示，简报内容暂不填写）。
// ============================================================

class BriefingState : public IGameState {
public:
    explicit BriefingState(int levelId);

    void handleEvent(const sf::Event& event, sf::RenderWindow& window) override;
    void update(float deltaTime) override;
    void render(sf::RenderWindow& window) override;
    void onEnter() override;
    void onExit() override;

    // ---- 回调设置 ----
    void setOnStart(std::function<void()> cb);
    void setOnBack(std::function<void()> cb);

    void setWindow(sf::RenderWindow* w) { m_window = w; }

private:
    BriefingPage m_page;
    sf::RenderWindow* m_window = nullptr;

    std::function<void()> m_onStart;
    std::function<void()> m_onBack;
};
