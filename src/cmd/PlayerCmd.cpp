#include "PlayerCmd.h"
#include <algorithm>

// ============================================================
// InputSnapshot::capture
// ============================================================

InputSnapshot InputSnapshot::capture(float dt, const sf::RenderWindow& window) {
    InputSnapshot in;
    in.dt        = dt;
    in.w         = sf::Keyboard::isKeyPressed(sf::Keyboard::Key::W);
    in.a         = sf::Keyboard::isKeyPressed(sf::Keyboard::Key::A);
    in.s         = sf::Keyboard::isKeyPressed(sf::Keyboard::Key::S);
    in.d         = sf::Keyboard::isKeyPressed(sf::Keyboard::Key::D);
    in.q         = sf::Keyboard::isKeyPressed(sf::Keyboard::Key::Q);
    in.e         = sf::Keyboard::isKeyPressed(sf::Keyboard::Key::E);
    in.lShift    = sf::Keyboard::isKeyPressed(sf::Keyboard::Key::LShift);
    in.lCtrl     = sf::Keyboard::isKeyPressed(sf::Keyboard::Key::LControl);
    in.z         = sf::Keyboard::isKeyPressed(sf::Keyboard::Key::Z);
    in.x         = sf::Keyboard::isKeyPressed(sf::Keyboard::Key::X);
    in.c         = sf::Keyboard::isKeyPressed(sf::Keyboard::Key::C);
    in.v         = sf::Keyboard::isKeyPressed(sf::Keyboard::Key::V);
    in.space     = sf::Keyboard::isKeyPressed(sf::Keyboard::Key::Space);
    in.mouseLeft  = sf::Mouse::isButtonPressed(sf::Mouse::Button::Left);
    in.mouseRight = sf::Mouse::isButtonPressed(sf::Mouse::Button::Right);
    in.mousePixel = sf::Mouse::getPosition(window);
    return in;
}

// ============================================================
// PlayerCmd::build
// ============================================================

ShipCommand PlayerCmd::build(const InputSnapshot& in,
                              const std::vector<UICommand>& uiCommands) {
    ShipCommand cmd;

    buildThrustCmd(cmd, in);
    buildRotationCmd(cmd, in);
    buildGunCmd(cmd, in);
    buildMissileCmd(cmd, in);
    buildInterceptorCmd(cmd, in);
    buildNukeDetonateCmd(cmd, in);
    consumeUICommands(cmd, uiCommands);

    return cmd;
}

// ============================================================
// 推进
// ============================================================

void PlayerCmd::buildThrustCmd(ShipCommand& cmd, const InputSnapshot& in) {
    if (!m_defaultCaps.canThrust) return;

    // 油门目标 (Z/X 递增/递减) — 区间来自 ShipConfig::control
    if (in.z) {
        m_throttleTarget += 1.f * in.dt;
        if (m_throttleTarget > m_control.throttleMax) m_throttleTarget = m_control.throttleMax;
    }
    if (in.x) {
        m_throttleTarget -= 1.f * in.dt;
        if (m_throttleTarget < m_control.throttleMin) m_throttleTarget = m_control.throttleMin;
    }

    // 加力目标 (LShift/LCtrl 递增/递减)
    if (m_defaultCaps.canAfterburner) {
        if (in.lShift) {
            m_afterburnerTarget += 1.f * in.dt;
            if (m_afterburnerTarget > m_control.afterburnerMax) m_afterburnerTarget = m_control.afterburnerMax;
        }
        if (in.lCtrl) {
            m_afterburnerTarget -= 1.f * in.dt;
            if (m_afterburnerTarget < 0.0f) m_afterburnerTarget = 0.0f;
        }
    }

    // W 键 → 推力启用
    if (in.w) {
        cmd.thrustRequest = 1.0f;
    } else {
        cmd.thrustRequest = 0.f;
    }

    // ★ 传递油门/加力目标给执行层
    cmd.throttleTarget    = m_throttleTarget;
    cmd.afterburnerTarget = m_afterburnerTarget;
    cmd.shiftHeld         = in.lShift;
}

// ============================================================
// 旋转
// ============================================================

void PlayerCmd::buildRotationCmd(ShipCommand& cmd, const InputSnapshot& in) {
    // Q/E → 旋转
    if (in.q) {
        cmd.turnRequest = -1.0f;
    } else if (in.e) {
        cmd.turnRequest = 1.0f;
    } else {
        cmd.turnRequest = 0.f;
    }

    // 鼠标位置 → 瞄准方向 (世界坐标, 由 PlayingState 预先转换)
    cmd.aimDirection = sf::Vector2f(
        static_cast<float>(in.mousePixel.x),
        static_cast<float>(in.mousePixel.y)
    );
    // ★ 常开瞄准点 aimPoint 不在此填: PlayingState 每帧用世界坐标 m_mouseWorld 覆盖
    //   (与 fireGun.aimPoint 同源), 避免把屏幕像素误当世界坐标 → 炮管跟踪偏移/不对称。
}

// ============================================================
// 主炮
// ============================================================

void PlayerCmd::buildGunCmd(ShipCommand& cmd, const InputSnapshot& in) {
    if (!m_defaultCaps.canFireGun) return;

    cmd.fireGun.active   = in.mouseLeft;
    cmd.fireGun.aimPoint = sf::Vector2f(
        static_cast<float>(in.mousePixel.x),
        static_cast<float>(in.mousePixel.y)
    );
}

// ============================================================
// 导弹
// ============================================================

void PlayerCmd::buildMissileCmd(ShipCommand& cmd, const InputSnapshot& in) {
    if (!m_defaultCaps.canLaunchMissile) return;

    // C 键 — 边沿触发 → 对舰导弹批次
    if (in.c && !m_cWasDown) {
        cmd.launchASM.active = true;
        // target 和 count 由 ShipPlayer 从 FireControl 读取
    }
    m_cWasDown = in.c;
}

void PlayerCmd::buildInterceptorCmd(ShipCommand& cmd, const InputSnapshot& in) {
    if (!m_defaultCaps.canLaunchMissile) return;

    // V 键 — 边沿触发 → 核拦截弹
    if (in.v && !m_vWasDown) {
        cmd.launchNuke.active = true;
        // aimPoint 由 ShipPlayer 从 FireControl 读取
    }
    m_vWasDown = in.v;
}

void PlayerCmd::buildNukeDetonateCmd(ShipCommand& cmd, const InputSnapshot& in) {
    if (!m_defaultCaps.canLaunchMissile) return;

    // 空格 — 边沿触发 → 引爆己方驾束核弹（在当前位置空爆）
    if (in.space && !m_spaceWasDown) {
        cmd.detonateNuke.active = true;
    }
    m_spaceWasDown = in.space;
}

// ============================================================
// UI 命令
// ============================================================

void PlayerCmd::consumeUICommands(ShipCommand& cmd,
                                   const std::vector<UICommand>& cmds) {
    for (const auto& uc : cmds) {
        switch (uc.type) {
        case UICommandType::ReactorStartup:
            cmd.reactor.active = true;
            cmd.reactor.mode   = ShipCommand::ReactorCmd::STARTUP;
            break;
        case UICommandType::ReactorStandby:
            cmd.reactor.active = true;
            cmd.reactor.mode   = ShipCommand::ReactorCmd::STANDBY;
            break;
        case UICommandType::ReactorCombat:
            cmd.reactor.active = true;
            cmd.reactor.mode   = ShipCommand::ReactorCmd::COMBAT;
            break;
        case UICommandType::ReactorShutdown:
            cmd.reactor.active = true;
            cmd.reactor.mode   = ShipCommand::ReactorCmd::SHUTDOWN;
            break;
        case UICommandType::ReactorDepress:
            cmd.reactor.active = true;
            cmd.reactor.mode   = ShipCommand::ReactorCmd::DEPRESS;
            break;
        default:
            break;
        }
    }
}
