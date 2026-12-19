#include "RailLauncher.h"
#include "../../entities/Missile.h"
#include "core/Constants.h"
#include "core/audio/music.h"
#include <cmath>
#include <algorithm>

namespace {

// 倾斜发射架开火对准上限：无论舰船主炮容差多大，发射架误差 ≤ ±5° 才允许出弹。
constexpr float kRailMaxFireAlignDeg = 5.f;

const Missile* findMissileById(const std::list<Missile>& missiles, unsigned long long id) {
    if (id == 0) return nullptr;
    for (const auto& m : missiles)
        if (m.getId() == id && !m.isDead()) return &m;
    return nullptr;
}

}  // namespace

RailLauncher::RailLauncher(const Config& cfg, int ownerType)
    : m_cfg(cfg)
    , m_ammo(cfg.ammo ? *cfg.ammo : MissileAmmoType{})
    , m_aim(cfg.cooldown_s, ownerType)
    , m_ownerType(ownerType)
    , m_capacity(0)
    , m_rounds(0)
    , m_reloads(std::max(0, cfg.reloads))
    , m_timer(std::max(0.001f, cfg.cooldown_s))
{
    m_cfg.ammo = nullptr;   // Config 里的指针只用于构造拷贝，不跨帧持有
    m_cfg.cooldown_s      = std::max(0.001f, m_cfg.cooldown_s);
    m_cfg.reloadTime_s    = std::max(0.f, m_cfg.reloadTime_s);
    m_cfg.tubesAcross     = std::max(1, m_cfg.tubesAcross);
    m_cfg.rows            = std::max(1, m_cfg.rows);
    m_cfg.railLength_m    = std::max(0.f, m_cfg.railLength_m);
    m_cfg.railHalfWidth_m = std::max(0.f, m_cfg.railHalfWidth_m);
    m_capacity = m_cfg.tubesAcross * m_cfg.rows;
    m_rounds   = m_capacity;
    m_aim.configureBarrel(cfg.mount);
}

const Missile* RailLauncher::findTarget(const std::list<Missile>& missiles) const {
    return findMissileById(missiles, m_order.targetId);
}

float RailLauncher::railSpread_m() const {
    const int n = std::max(2, m_cfg.tubesAcross);
    return 2.f * m_cfg.railHalfWidth_m / static_cast<float>(n - 1);
}

bool RailLauncher::canTake(const LaunchCommand& cmd, float shipWorldAngleRad,
                           const std::list<Missile>& missiles) const {
    if (!isAlive() || m_reloading || m_rounds <= 0) return false;
    const Missile* tgt = findMissileById(missiles, cmd.targetId);
    if (!tgt) return false;

    const sf::Vector2f c = mountPoint(sf::Vector2f{});
    const sf::Vector2f d = tgt->getPosition() - c;
    if (d.x * d.x + d.y * d.y < 1e-6f) return false;
    return m_aim.targetInArc(shipWorldAngleRad, std::atan2(d.y, d.x));
}

RailLauncher::Result RailLauncher::update(float dt, sf::Vector2f hostPos,
                                          sf::Vector2f hostVel,
                                          float shipWorldAngleRad, float tolRad,
                                          std::list<Missile>& missiles) {
    m_timer += dt;

    if (!m_reloading && m_rounds <= 0 && m_reloads > 0) {
        m_reloading = true;
        m_reloadTimer = 0.f;
    }
    if (m_reloading) {
        m_reloadTimer += dt;
        if (m_reloadTimer >= m_cfg.reloadTime_s) {
            m_rounds = m_capacity;
            m_nextTube = 0;
            --m_reloads;
            m_reloading = false;
            m_reloadTimer = 0.f;
        }
    }

    if (!m_hasOrder) return Result::Idle;
    if (!isAlive()) { m_hasOrder = false; return Result::Returned; }   // 发射架被毁：订单退回

    const Missile* tgt = findTarget(missiles);
    if (!tgt) { m_hasOrder = false; return Result::Discarded; }

    const sf::Vector2f c = mountPoint(hostPos);
    const sf::Vector2f d = tgt->getPosition() - c;
    if (d.x * d.x + d.y * d.y < 1e-6f) { m_hasOrder = false; return Result::Discarded; }
    const float targetAng = std::atan2(d.y, d.x);

    // 转向途中目标离开射界 → 退回订单，避免发射架被卡住
    if (!m_aim.targetInArc(shipWorldAngleRad, targetAng)) {
        m_hasOrder = false;
        return Result::Returned;
    }

    const float fireTolRad = std::min(tolRad, kRailMaxFireAlignDeg * Const::PI / 180.f);
    m_aim.trackTurret(dt, shipWorldAngleRad, targetAng, fireTolRad);
    if (m_reloading || m_timer < m_cfg.cooldown_s || !m_aim.isAligned())
        return Result::Idle;

    const sf::Vector2f dir = m_aim.barrelWorldDir(shipWorldAngleRad);
    const sf::Vector2f n(-dir.y, dir.x);
    const float off = (m_cfg.tubesAcross > 1)
        ? (static_cast<float>(m_nextTube) - 0.5f * static_cast<float>(m_cfg.tubesAcross - 1))
              * railSpread_m()
        : 0.f;
    const sf::Vector2f spawn = c + dir * (m_cfg.railLength_m * 0.5f) + n * off;

    LaunchCommand cmd = m_order;
    missiles.emplace_back(spawn, hostVel + dir * m_cfg.launchSpeed_mps,
                          m_ownerType, const_cast<Missile*>(tgt), m_ammo, cmd);

    if (m_ownerType == 0)
        SoundEffectPlayer::getInstance().play("launch", 120.f, 1.f);

    --m_rounds;
    m_nextTube = (m_nextTube + 1) % std::max(1, m_cfg.tubesAcross);
    m_timer = 0.f;
    m_hasOrder = false;
    return Result::Served;
}
