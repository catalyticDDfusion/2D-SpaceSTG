#include "PlayerCmd.h"
#include <algorithm>

// ============================================================
// InputSnapshot::capture
// ============================================================

InputSnapshot InputSnapshot::capture(float dt, const sf::RenderWindow& window) {
    InputSnapshot in;
    in.dt        = dt;
    in.mousePixel = sf::Mouse::getPosition(window);
    // ★ 失焦 → 其余全 false（开火 / 推进 / 导弹都是轮询的，事件层拦不到这里）
    if (!window.hasFocus()) return in;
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
    return in;
}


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


void PlayerCmd::buildThrustCmd(ShipCommand& cmd, const InputSnapshot& in) {
    if (!m_defaultCaps.canThrust) return;

    if (in.z) {
        m_throttleTarget += 1.f * in.dt;
        if (m_throttleTarget > m_control.throttleMax) m_throttleTarget = m_control.throttleMax;
    }
    if (in.x) {
        m_throttleTarget -= 1.f * in.dt;
        if (m_throttleTarget < m_control.throttleMin) m_throttleTarget = m_control.throttleMin;
    }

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

    if (in.w) {
        cmd.thrustRequest = 1.0f;
    } else {
        cmd.thrustRequest = 0.f;
    }

    cmd.throttleTarget    = m_throttleTarget;
    cmd.afterburnerTarget = m_afterburnerTarget;
    cmd.shiftHeld         = in.lShift;
}


void PlayerCmd::buildRotationCmd(ShipCommand& cmd, const InputSnapshot& in) {
    if (in.q) {
        cmd.turnRequest = -1.0f;
    } else if (in.e) {
        cmd.turnRequest = 1.0f;
    } else {
        cmd.turnRequest = 0.f;
    }

    // ★ 主炮瞄准(gun.aimPos=鼠标世界点)不在此填: PlayingState 每帧覆盖(见其装配段)。
}


void PlayerCmd::buildGunCmd(ShipCommand& cmd, const InputSnapshot& in) {
    if (!m_defaultCaps.canFireGun) return;

    cmd.gun.fire = in.mouseLeft;
}


void PlayerCmd::buildMissileCmd(ShipCommand& cmd, const InputSnapshot& in) {
    if (!m_defaultCaps.canLaunchMissile) return;

    if (in.c && !m_cWasDown) {
        cmd.launchASM.active = true;
    }
    m_cWasDown = in.c;
}

void PlayerCmd::buildInterceptorCmd(ShipCommand& cmd, const InputSnapshot& in) {
    if (!m_defaultCaps.canLaunchMissile) return;

    if (in.v && !m_vWasDown) {
        cmd.launchNuke.active = true;
    }
    m_vWasDown = in.v;
}

void PlayerCmd::buildNukeDetonateCmd(ShipCommand& cmd, const InputSnapshot& in) {
    if (!m_defaultCaps.canLaunchMissile) return;

    if (in.space && !m_spaceWasDown) {
        cmd.detonateNuke.active = true;
    }
    m_spaceWasDown = in.space;
}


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
        case UICommandType::GunSelectSlot:
            cmd.gun.selectSlot = uc.intParam;
            break;
        case UICommandType::MissileSelectAmmo:
            m_selectAmmoId = uc.strParam;
            cmd.missile.selectAmmoId = m_selectAmmoId.empty() ? nullptr : m_selectAmmoId.c_str();
            break;
        case UICommandType::InterceptorSelectAmmo:
            m_selectInterceptorId = uc.strParam;
            cmd.missile.selectInterceptorId =
                m_selectInterceptorId.empty() ? nullptr : m_selectInterceptorId.c_str();
            break;
        case UICommandType::SetWeaponMode:
            cmd.weaponMode.group = uc.intParam;
            cmd.weaponMode.mode  = static_cast<EngageMode>(uc.intParam2);
            break;
        case UICommandType::SetRailGroupEnabled:
            cmd.railGroup.group   = uc.intParam;
            cmd.railGroup.enabled = (uc.intParam2 != 0);
            break;
        case UICommandType::SetReactorEquilTemp:
            cmd.reactor.active        = true;
            cmd.reactor.setEquilTemp  = true;
            cmd.reactor.equilTemp_keV = uc.floatParam;
            break;
        default:
            break;
        }
    }
}
