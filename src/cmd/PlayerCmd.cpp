#include "PlayerCmd.h"
#include <algorithm>

// ============================================================
// InputSnapshot::capture
// ============================================================

InputSnapshot InputSnapshot::capture(float dt, const sf::RenderWindow& window) {
    InputSnapshot in;
    in.dt        = dt;
    in.mousePixel = sf::Mouse::getPosition(window);   // 先取像素：失焦时鎄准不至于跳到 (0,0)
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

    // 玩家旋转由 Q/E(turnRequest) 驱动，不读 aimDirection；aimDirection 仅敌舰转向使用。
    // ★ 主炮瞄准(gun.aimPos=鼠标世界点)不在此填: PlayingState 每帧覆盖(见其装配段)。
}

// ============================================================
// 主炮
// ============================================================

void PlayerCmd::buildGunCmd(ShipCommand& cmd, const InputSnapshot& in) {
    if (!m_defaultCaps.canFireGun) return;

    // 只表达"扣扳机"；瞄准(火控开 + mode0 + aimPos=鼠标世界点)由 PlayingState 每帧填，
    // 因需视口把像素坐标换世界坐标。避免把屏幕像素误当世界坐标 → 炮管跟踪偏移。
    cmd.gun.fire = in.mouseLeft;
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

    // V 键 — 边沿触发 → 鼠标制导核弹（无实体目标，指向点由 FireControl 从鼠标每帧同步）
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
        case UICommandType::GunSelectSlot:
            cmd.gun.selectSlot = uc.intParam;
            break;
        case UICommandType::MissileSelectAmmo:
            cmd.missile.selectAmmoId = uc.strParam;
            break;
        case UICommandType::InterceptorSelectAmmo:
            cmd.missile.selectInterceptorId = uc.strParam;
            break;
        case UICommandType::SetWeaponMode:
            cmd.weaponMode.group = uc.intParam;
            cmd.weaponMode.mode  = static_cast<EngageMode>(uc.intParam2);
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
