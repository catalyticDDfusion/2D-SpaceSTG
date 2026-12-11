#pragma once
#include "ShipCommand.h"
#include "ShipCapabilities.h"
#include "../contract/CommandQueue.h"
#include "../contract/TelemetrySnapshot.h"
#include "../shipyard/ShipConfig.h"   // ControlDef
#include <SFML/Graphics.hpp>
#include <string>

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

class Body;

class PlayerCmd {
public:
    PlayerCmd() = default;

    void bindCapabilities(const ShipCapabilities& caps) { m_defaultCaps = caps; }
    const ShipCapabilities& caps() const { return m_defaultCaps; }

    void setControl(const ControlDef& c) { m_control = c; }

    ShipCommand build(const InputSnapshot& input,
                       const std::vector<UICommand>& uiCommands);

    float getThrottleTarget()    const { return m_throttleTarget; }

    void setThrottleTarget(float t)    { m_throttleTarget = t; }
    void setAfterburnerTarget(float ab) { m_afterburnerTarget = ab; }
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

    // 点名弹种 id 的【本层副本】：ShipCommand 只持 const char*，
    //   若直接指向 UICommand::strParam，命令队列一旦析构就悬空。
    std::string m_selectAmmoId;
    std::string m_selectInterceptorId;
};
