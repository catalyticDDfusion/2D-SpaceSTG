#include "StateMachine.h"
#include <cassert>

StateMachine::~StateMachine() {
    m_pending.clear();
    while (!m_stack.empty()) {
        m_stack.back()->onExit();
        m_stack.pop_back();
    }
}

// ============================================================
// 公开接口 — 全部延迟执行
// ============================================================

void StateMachine::replace(std::unique_ptr<IGameState> state,
                           TransitionType transition, float duration) {
    state->setStateMachine(this);
    PendingAction a;
    a.action     = Action::Replace;
    a.state      = std::move(state);
    a.transition = transition;
    a.duration   = duration;
    m_pending.push_back(std::move(a));
}

void StateMachine::push(std::unique_ptr<IGameState> state) {
    state->setStateMachine(this);
    PendingAction a;
    a.action = Action::Push;
    a.state  = std::move(state);
    m_pending.push_back(std::move(a));
}

void StateMachine::pop() {
    PendingAction a;
    a.action = Action::Pop;
    m_pending.push_back(std::move(a));
}

void StateMachine::clear() {
    PendingAction a;
    a.action = Action::Clear;
    m_pending.push_back(std::move(a));
}


void StateMachine::replaceImmediate(std::unique_ptr<IGameState> state,
                                    TransitionType transition, float duration) {
    if (transition == TransitionType::None || m_stack.empty()) {
        if (!m_stack.empty()) {
            m_stack.back()->onExit();
            m_stack.pop_back();
        }
        m_stack.push_back(std::move(state));
        m_stack.back()->onEnter();
    } else {
        m_transitioning = true;
        m_transType = transition;
        m_transDuration = duration;
        m_transTimer = 0.f;

        if (!m_stack.empty()) {
            m_stack.back()->onExit();
            m_oldState = std::move(m_stack.back());
            m_stack.pop_back();
        }

        m_stack.push_back(std::move(state));
        m_stack.back()->onEnter();
    }
}

void StateMachine::pushImmediate(std::unique_ptr<IGameState> state) {
    if (!m_stack.empty())
        m_stack.back()->onPause();

    m_stack.push_back(std::move(state));
    m_stack.back()->onEnter();
}

void StateMachine::popImmediate() {
    if (m_stack.empty()) return;

    m_stack.back()->onExit();
    m_stack.pop_back();

    if (!m_stack.empty())
        m_stack.back()->onResume();
}


void StateMachine::flushPending() {
    // 防止递归：flushPending 期间产生的新动作会在下一轮处理
    auto pending = std::move(m_pending);
    m_pending.clear();

    for (auto& a : pending) {
        switch (a.action) {
        case Action::Replace:
            replaceImmediate(std::move(a.state), a.transition, a.duration);
            break;
        case Action::Push:
            pushImmediate(std::move(a.state));
            break;
        case Action::Pop:
            popImmediate();
            break;
        case Action::Clear:
            while (!m_stack.empty()) {
                m_stack.back()->onExit();
                m_stack.pop_back();
            }
            break;
        }
    }
}


void StateMachine::handleEvent(const sf::Event& event, sf::RenderWindow& window) {
    flushPending();
    if (m_stack.empty()) return;

    m_stack.back()->handleEvent(event, window);
    flushPending();
}

void StateMachine::update(float deltaTime) {
    flushPending();
    if (m_transitioning) {
        m_transTimer += deltaTime;
        if (m_transTimer >= m_transDuration) {
            m_transitioning = false;
            m_oldState.reset();
        }
    }

    if (m_stack.empty()) return;

    m_stack.back()->update(deltaTime);
    flushPending();
}

void StateMachine::render(sf::RenderWindow& window) {
    flushPending();
    if (m_stack.empty()) return;

    int startIdx = static_cast<int>(m_stack.size()) - 1;
    while (startIdx > 0 && m_stack[startIdx]->isTransparent())
        --startIdx;

    if (m_transitioning && m_oldState && m_transType == TransitionType::Fade) {
        m_oldState->render(window);
    }

    for (size_t i = static_cast<size_t>(startIdx); i < m_stack.size(); ++i) {
        m_stack[i]->render(window);
    }
    flushPending();
}

// 本 tick 末尾的运动学推进 —— 只发给栈顶状态（暂停时栈顶是浮动层 → 世界不推进）。
// ★ 必须在 render 之后被调用，见 IGameState::updateKinematics 的时序说明。
void StateMachine::updateKinematics(float deltaTime) {
    flushPending();
    if (m_stack.empty()) return;
    m_stack.back()->updateKinematics(deltaTime);
    flushPending();
}
