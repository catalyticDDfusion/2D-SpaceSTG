#pragma once
#include "IGameState.h"
#include <memory>
#include <vector>
#include <functional>

// ============================================================
// TransitionType — 状态切换过渡效果
// ============================================================
enum class TransitionType {
    None,
    Fade,
};

// ============================================================
// StateMachine — 状态栈
// ============================================================
// 维护一个 IGameState 栈，栈顶为当前活跃状态。
//
// 关键方法:
//   replace(state)  — 弹出栈顶 + 压入新状态（大多数场景用这个）
//   push(state)     — 保留当前 + 压入新状态（透明浮层如 Paused；
//                     ★ 也支持不透明状态——编辑器压栈保留，测试后 pop 回来）
//   pop()           — 弹出当前状态，恢复下层
//
// ★ 安全机制：所有状态切换操作都会延迟到当前 dispatch 结束后执行。
//   这防止了状态在 handleEvent/update/render 回调中修改栈导致的迭代器失效。
//
// update 从栈顶向下传递，遇到 isTransparent()==false 时停止。
// render 从第一个不透明状态开始，向上逐层绘制（底部→顶部）。
// ============================================================

class StateMachine {
public:
    StateMachine() = default;
    ~StateMachine();

    // 禁止拷贝
    StateMachine(const StateMachine&) = delete;
    StateMachine& operator=(const StateMachine&) = delete;

    // ---- 状态操作（延迟执行）----

    /// 替换栈顶状态
    void replace(std::unique_ptr<IGameState> state,
                 TransitionType transition = TransitionType::None,
                 float duration = 0.3f);

    /// 压入透明状态
    void push(std::unique_ptr<IGameState> state);

    /// 弹出当前状态
    void pop();

    /// 弹出所有状态
    void clear();

    /// 是否为空
    bool empty() const { return m_stack.empty(); }

    /// 当前栈深度
    size_t depth() const { return m_stack.size(); }

    // ---- 每帧分发 ----
    void handleEvent(const sf::Event& event, sf::RenderWindow& window);
    void update(float deltaTime);
    void render(sf::RenderWindow& window);

    // ---- 过渡动画 ----
    bool isTransitioning() const { return m_transitioning; }

private:
    // 待处理动作类型
    enum class Action { Replace, Push, Pop, Clear };

    struct PendingAction {
        Action action;
        std::unique_ptr<IGameState> state;
        TransitionType transition = TransitionType::None;
        float duration = 0.3f;
    };

    // 立即执行（内部使用，不排队）
    void replaceImmediate(std::unique_ptr<IGameState> state,
                          TransitionType transition, float duration);
    void pushImmediate(std::unique_ptr<IGameState> state);
    void popImmediate();

    // 执行所有待处理动作
    void flushPending();

    std::vector<std::unique_ptr<IGameState>> m_stack;
    std::vector<PendingAction> m_pending;

    // 过渡动画状态
    bool m_transitioning = false;
    TransitionType m_transType = TransitionType::None;
    float m_transTimer = 0.f;
    float m_transDuration = 0.f;
    std::unique_ptr<IGameState> m_oldState;
};
