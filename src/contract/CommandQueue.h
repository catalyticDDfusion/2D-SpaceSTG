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
    GunAmmoNext,     // 主炮弹种切换：切到下一个有弹的槽（增量语义，不携带槽号）
    MissileAmmoNext, // 导弹选型切换：切到下一个有弹的弹种（增量语义，不携带弹种）
    // ── 直接选中指定项（右下武器选择框：点某一行 → 直接切到它）──
    // ★ 与上面的 "Next" 相对：这两个【携带目标】。
    //   GunAmmoSelect     —— intParam = 主炮槽下标（= TelemetrySnapshot::TurretStatus::slots 下标）
    //   MissileAmmoSelect —— strParam = 弹种 id（= TelemetrySnapshot::MissileTypeStatus::id）
    //   导弹为什么用 id 不用行号：候选行序由弹架内槽序决定，会随装配变化漂移；
    //   而 id 是注册表驻留字符串（进程级存活），由执行层在自己的候选序里解析，不依赖 UI 行序。
    GunAmmoSelect,
    MissileAmmoSelect,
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
    // 字符串参数（目前只有 MissileAmmoSelect 用）。指向遥测里的驻留字符串，
    // 进程级存活，故此处不拥有、不释放。
    const char* strParam = nullptr;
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
