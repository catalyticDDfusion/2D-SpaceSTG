#pragma once
#include <vector>
#include <string>

// ============================================================
// CommandQueue — UI 产生的命令队列
// ============================================================
// UI 输入控件 push 命令到此队列，PlayerCmd 每帧 drain 消费。
// ============================================================

enum class UICommandType {
    None,
    ReactorStartup,
    ReactorStandby,
    ReactorCombat,
    ReactorShutdown,
    ReactorDepress,
    // 未来:
    // RadarToggle,
    // ECMToggle,
    // MissileLock,
    // WeaponGroupSelect,
};

struct UICommand {
    UICommandType type = UICommandType::None;
    int  intParam  = 0;
    float floatParam = 0.f;
};

class CommandQueue {
public:
    void push(const UICommand& cmd) { m_queue.push_back(cmd); }
    void push(UICommandType type, int ip = 0, float fp = 0.f) {
        m_queue.push_back({type, ip, fp});
    }

    std::vector<UICommand> drain() {
        std::vector<UICommand> result;
        result.swap(m_queue);
        return result;
    }

    bool empty() const { return m_queue.empty(); }

private:
    std::vector<UICommand> m_queue;
};
