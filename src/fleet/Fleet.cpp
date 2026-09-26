#include "Fleet.h"
#include <cmath>

// ============================================================
// 编队：单纵队（常数集中处，便于调）
// ============================================================
// 成员沿舰队朝向排成一列：i=0 领队（位于锚点），依次向后。
// 间距须 > 船体长度（~100m），防重叠碰撞。
namespace {
constexpr float kColumnSpacing = 250.f;   // 纵队前后间距 (m)
}

Fleet::Fleet(int id, FleetRole role)
    : m_id(id)
    , m_role(role)
{
}

void Fleet::prune(const std::vector<FleetMemberInfo>& info) {
    std::vector<int> keep;
    keep.reserve(m_members.size());
    for (int idx : m_members) {
        if (idx < 0 || idx >= static_cast<int>(info.size())) continue;
        const FleetMemberInfo& mi = info[idx];
        // 死亡（含残骸）或不能机动（引擎被毁/无余料）→ detach（自生自灭）
        if (!mi.alive || !mi.canManeuver) continue;
        keep.push_back(idx);
    }
    m_members.swap(keep);
}

void Fleet::updateStations() {
    m_stations.assign(m_members.size(), Station{});

    // 归一化朝向
    sf::Vector2f f = m_order.facing;
    float fl = std::sqrt(f.x * f.x + f.y * f.y);
    f = (fl > 1e-6f) ? sf::Vector2f(f / fl) : sf::Vector2f(1.f, 0.f);

    // 单纵队：i=0 领队（在锚点），依次沿 -facing 向后排一列
    for (std::size_t i = 0; i < m_members.size(); ++i) {
        const float back = static_cast<float>(i) * kColumnSpacing;
        Station s;
        s.pos   = m_order.anchor - f * back;
        s.vel   = m_order.anchorVel;
        s.accel = m_order.anchorAccel;   // 前导加速度（环绕=向心，由引擎提供）
        s.coast = m_order.coast;          // 滑行/迎弹段：单舰不推进（EnemyCmd 忽略 guidance）
        s.forwardCone = m_order.forwardCone;
        s.coneDir     = m_order.coneDir;
        s.weaponsFree = m_order.weaponsFree;
        m_stations[i] = s;
    }
}

const Station* Fleet::stationOf(int enemyIndex) const {
    for (std::size_t i = 0; i < m_members.size(); ++i) {
        if (m_members[i] == enemyIndex) return &m_stations[i];
    }
    return nullptr;
}
