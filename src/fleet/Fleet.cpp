#include "Fleet.h"
#include <cmath>

// ============================================================
// 编队预设（常数集中处，便于调；待决策律细化后可移入配置）
// ============================================================
// 偏移沿舰队朝向 facing 排布：Screen 凸前、Core 稍后、Support 更后、Flag 居中；
// 同角色成员再沿垂直方向按成员序横向展开，避免重叠。
namespace {
constexpr float kCoreBack    = 120.f;   // Core 相对锚点后退 (m)
constexpr float kScreenFwd   = 200.f;   // Screen 相对锚点前出 (m)
constexpr float kSupportBack = 300.f;   // Support 相对锚点后退 (m)
constexpr float kSpacing     = 80.f;    // 同角色成员横向间距 (m)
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
    const sf::Vector2f perp(-f.y, f.x);

    // 角色轴向偏移
    float off = 0.f;
    switch (m_role) {
    case FleetRole::Flag:    off = 0.f;           break;
    case FleetRole::Core:    off = -kCoreBack;    break;
    case FleetRole::Screen:  off = kScreenFwd;    break;
    case FleetRole::Support: off = -kSupportBack; break;
    }

    const float n = static_cast<float>(m_members.size());
    for (std::size_t i = 0; i < m_members.size(); ++i) {
        const float lateral = (static_cast<float>(i) - (n - 1.f) * 0.5f) * kSpacing;
        Station s;
        s.pos   = m_order.anchor + f * off + perp * lateral;
        s.vel   = m_order.anchorVel;
        s.accel = m_order.anchorAccel;   // 前导加速度（环绕=向心，由引擎提供）
        s.coast = m_order.coast;          // 滑行/迎弹段：单舰不推进（EnemyCmd 忽略 guidance）
        m_stations[i] = s;
    }
}

const Station* Fleet::stationOf(int enemyIndex) const {
    for (std::size_t i = 0; i < m_members.size(); ++i) {
        if (m_members[i] == enemyIndex) return &m_stations[i];
    }
    return nullptr;
}
