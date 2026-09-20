#pragma once
#include <SFML/Graphics.hpp>

class StateMachine;

// ============================================================
// IGameState — 游戏状态基类（策略模式）
// ============================================================
// 每个状态是一个自治的"迷你 Game"，拥有自己的数据、更新和渲染。
// 状态之间通过 StateMachine 的 push/replace/pop 切换。
//
// 生命周期:
//   onEnter → (onPause → onResume)* → onExit
//
// 透明状态 (transparent):
//   如 Paused / Settings 覆盖在 Playing 上面时，
//   下层状态继续渲染但可选是否继续更新。
// ============================================================

class IGameState {
public:
    virtual ~IGameState() = default;

    // ---- 状态机绑定 ----
    void setStateMachine(StateMachine* fsm) { m_fsm = fsm; }

    // ---- 生命周期 ----
    virtual void onEnter()  {}
    virtual void onExit()   {}
    virtual void onPause()  {}   // 被其他状态 push 覆盖时
    virtual void onResume() {}   // 覆盖者 pop 后恢复

    // ---- 每帧 ----
    // 帧序：handleEvent → update（读本 tick 状态、算力）→ render（画同一状态）
    //       → updateKinematics（本 tick 末尾：运动学推进一步）
    // ★ updateKinematics 是【位姿的唯一写点】，且必须晚于 render —— 这样本帧的物理
    //   与本帧的绘制读到的永远是同一个状态，不存在“半帧错位”。
    //   默认空实现：只有持有世界的状态（PlayingState）需要它。
    virtual void handleEvent(const sf::Event& event, sf::RenderWindow& window) = 0;
    virtual void update(float deltaTime) = 0;
    virtual void render(sf::RenderWindow& window) = 0;
    virtual void updateKinematics(float deltaTime) {}

    // ---- 属性 ----
    /// 透明状态：下层状态也继续更新和渲染
    virtual bool isTransparent() const { return false; }

protected:
    StateMachine* m_fsm = nullptr;
};

