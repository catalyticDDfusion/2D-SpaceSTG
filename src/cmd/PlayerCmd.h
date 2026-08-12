#pragma once
#include "ShipCommand.h"
#include "ShipCapabilities.h"
#include "../ui/core/CommandQueue.h"
#include "../ui/core/TelemetrySnapshot.h"
#include "../shipyard/ShipConfig.h"   // ControlDef
#include <SFML/Graphics.hpp>

// ============================================================
// InputSnapshot — 一帧的原始输入快照 (纯数据)
// ============================================================
struct InputSnapshot {
    bool w = false, a = false, s = false, d = false;
    bool q = false, e = false;
    bool lShift = false, lCtrl = false;
    bool z = false, x = false;
    bool c = false;
    bool v = false;
    bool space = false;              // 引爆核弹
    bool mouseLeft = false, mouseRight = false;
    sf::Vector2i mousePixel;
    float dt = 0.f;

    static InputSnapshot capture(float deltaTime, const sf::RenderWindow& window);
};

// ============================================================
// PlayerCmd — 人类玩家指令层
// ============================================================
// 职责: 读原始输入 + UI命令队列 + 飞船能力, 产出 ShipCommand。
// 不持有任何子系统引用，不调用任何游戏逻辑。
// ============================================================

class Body;  // 前向声明

class PlayerCmd {
public:
    PlayerCmd() = default;

    // 换船时调用
    void bindCapabilities(const ShipCapabilities& caps) { m_defaultCaps = caps; }
    const ShipCapabilities& caps() const { return m_defaultCaps; }

    // 操控手感（油门/加力区间，来自 ShipConfig::control）
    void setControl(const ControlDef& c) { m_control = c; }

    // 每帧主接口
    ShipCommand build(const InputSnapshot& input,
                       const std::vector<UICommand>& uiCommands);

    // 获取当前油门/加力目标 (供 ShipPlayer 执行 ramp)
    float getThrottleTarget()    const { return m_throttleTarget; }
    float getAfterburnerTarget() const { return m_afterburnerTarget; }

    // 供外部设置目标 (HUD/调试)
    void setThrottleTarget(float t)    { m_throttleTarget = t; }
    void setAfterburnerTarget(float ab) { m_afterburnerTarget = ab; }
    // 引擎限幅回读: 每帧从 ShipPlayer 同步衰减后的 k
    void syncAfterburner(float actual)  { m_afterburnerTarget = actual; }

private:
    void buildThrustCmd(ShipCommand& cmd, const InputSnapshot& in);
    void buildRotationCmd(ShipCommand& cmd, const InputSnapshot& in);
    void buildGunCmd(ShipCommand& cmd, const InputSnapshot& in);
    void buildMissileCmd(ShipCommand& cmd, const InputSnapshot& in);
    void buildInterceptorCmd(ShipCommand& cmd, const InputSnapshot& in);
    void buildNukeDetonateCmd(ShipCommand& cmd, const InputSnapshot& in);
    void consumeUICommands(ShipCommand& cmd, const std::vector<UICommand>& cmds);

    ShipCapabilities m_defaultCaps;  // 持有值，不是指针
    ControlDef       m_control;      // 操控手感（油门/加力区间）

    // 玩家自身状态（油门/加力有记忆，Z/X 递增）
    float m_throttleTarget    = 1.0f;
    float m_afterburnerTarget = 0.f;

    // 防止按住键反复触发离散操作
    bool m_cWasDown       = false;
    bool m_vWasDown       = false;
    bool m_spaceWasDown   = false;
    bool m_ecmToggleState = false;
};
