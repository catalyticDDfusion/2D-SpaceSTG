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
    consumeUICommands(cmd, uiCommands);

    return cmd;
}

// ============================================================
// 推进
// ============================================================

void PlayerCmd::buildThrustCmd(ShipCommand& cmd, const InputSnapshot& in) {
    if (!m_defaultCaps.canThrust) return;

    // 油门目标 (Z/X 递增/递减)
    if (in.z) {
        m_throttleTarget += 1.f * in.dt;
        if (m_throttleTarget > 4.0f) m_throttleTarget = 4.0f;
    }
    if (in.x) {
        m_throttleTarget -= 1.f * in.dt;
        if (m_throttleTarget < 0.25f) m_throttleTarget = 0.25f;
    }

    // 加力目标 (LShift/LCtrl 递增/递减)
    if (m_defaultCaps.canAfterburner) {
        if (in.lShift) {
            m_afterburnerTarget += 1.f * in.dt;
            if (m_afterburnerTarget > 1.0f) m_afterburnerTarget = 1.0f;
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

    // C 键 — 边沿触发 (按下瞬间, 不是按住)
    if (in.c && !m_cWasDown) {
        cmd.launchMissile.active = true;
        // target 由 PlayingState 填入 (需要敌人列表)
    }
    m_cWasDown = in.c;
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
