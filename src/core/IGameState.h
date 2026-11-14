#pragma once
#include <SFML/Graphics.hpp>

class StateMachine;

// ============================================================
// IGameState — 游戏状态基类（策略模式）
// ============================================================
// 生命周期:
//   onEnter → (onPause → onResume)* → onExit
//
// ============================================================

class IGameState {
public:
    virtual ~IGameState() = default;

    void setStateMachine(StateMachine* fsm) { m_fsm = fsm; }

    virtual void onEnter()  {}
    virtual void onExit()   {}
    virtual void onPause()  {}   // 被其他状态 push 覆盖时
    virtual void onResume() {}   // 覆盖者 pop 后恢复

    // ---- 每帧 ----
    // ★ updateKinematics 是【位姿的唯一写点】，且必须晚于 render —— 这样本帧的物理
    //   与本帧的绘制读到的永远是同一个状态，不存在“半帧错位”。
    virtual void handleEvent(const sf::Event& event, sf::RenderWindow& window) = 0;
    virtual void update(float deltaTime) = 0;
    virtual void render(sf::RenderWindow& window) = 0;
    virtual void updateKinematics(float deltaTime) {}

    virtual bool isTransparent() const { return false; }

protected:
    StateMachine* m_fsm = nullptr;
};

