#pragma once
#include <vector>
#include <string>

// ============================================================
// CommandQueue — 输入控件 → cmd 的命令队列（ui → cmd 的契约）
// ============================================================
// UI 输入控件 push 命令到此队列，PlayerCmd 每帧 drain 消费。
// ★ 归 contract/ 而不是 ui/core/：生产方是 ui、消费方是 cmd，两边都不该拥有它。
// ============================================================

enum class UICommandType {
    None,
    ReactorStartup,
    ReactorStandby,
    ReactorCombat,
    ReactorShutdown,
    ReactorDepress,
    GunSelectSlot,         // 主炮备弹点名：切到指定槽（intParam = 槽号）
    MissileSelectAmmo,     // 反舰弹选型点名：切到指定弹种（strParam = 弹种 id）
    InterceptorSelectAmmo, // 拦截弹选型点名：切到指定弹种（strParam = 弹种 id）
    SetWeaponMode,         // 武器组交战模式：intParam = WeaponGroup，intParam2 = EngageMode
    SetReactorEquilTemp,   // 反应堆平衡温度（可拖动条）：floatParam = 温度 (keV)
    // 未来:
    // RadarToggle,
    // ECMToggle,
    // MissileLock,
};

struct UICommand {
    UICommandType type = UICommandType::None;
    int  intParam  = 0;
    int  intParam2 = 0;               // 第二整型载荷（组 + 模式这类二元参数）
    float floatParam = 0.f;
    const char* strParam = nullptr;   // 字符串载荷（点名弹种 id）；指向进程级驻留字符串
};

class CommandQueue {
public:
    void push(const UICommand& cmd) { m_queue.push_back(cmd); }
    void push(UICommandType type, int ip = 0, float fp = 0.f, const char* sp = nullptr) {
        m_queue.push_back({type, ip, 0, fp, sp});
    }
    // 二元整型载荷（武器组 + 模式）专用重载
    void push2(UICommandType type, int ip, int ip2) {
        m_queue.push_back({type, ip, ip2, 0.f, nullptr});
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
