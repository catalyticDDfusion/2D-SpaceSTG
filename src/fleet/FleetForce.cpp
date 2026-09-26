#include "FleetForce.h"

// ============================================================
// FleetForce — 装配与调度
// ============================================================

void FleetForce::clear() {
    m_fleets.clear();
    m_stationTable.clear();
    m_hasStation.clear();
    // 决策者不随世界重建销毁：它是策略对象，跨关卡保留。
}

Fleet& FleetForce::addFleet(int id, FleetRole role) {
    m_fleets.emplace_back(id, role);
    return m_fleets.back();
}

Fleet* FleetForce::findFleet(int id) {
    for (Fleet& f : m_fleets) {
        if (f.id() == id) return &f;
    }
    return nullptr;
}

void FleetForce::setCommander(std::unique_ptr<FleetCommander> commander) {
    m_commander = std::move(commander);
}

// 职能变更 seam —— 规则待定，当前不做任何事。
void FleetForce::updateRoles(float /*dt*/) {
}

void FleetForce::update(const std::vector<FleetMemberInfo>& members,
                        const FleetWorld& world, float dt) {
    // ① 职能变更（预留 seam）
    updateRoles(dt);

    // ② 维护：剔除死亡成员 / detach 瘫痪成员
    for (Fleet& f : m_fleets) f.prune(members);

    // 无决策者 → 不解算阵位（stationOf 返回 nullptr，上层回退"原地保持"）
    if (!m_commander) {
        m_stationTable.clear();
        m_hasStation.clear();
        return;
    }

    // ③ 聚合 FleetState（质心/平均速度/存活数）
    std::vector<FleetState> states(m_fleets.size());
    for (std::size_t i = 0; i < m_fleets.size(); ++i) {
        const Fleet& f = m_fleets[i];
        FleetState st;
        st.id   = f.id();
        st.role = f.role();

        sf::Vector2f sumPos(0.f, 0.f), sumVel(0.f, 0.f);
        int n = 0;
        for (int idx : f.members()) {
            if (idx < 0 || idx >= static_cast<int>(members.size())) continue;
            const FleetMemberInfo& mi = members[idx];
            sumPos += mi.pos;
            sumVel += mi.vel;
            ++n;
        }
        if (n > 0) {
            st.centroid     = sumPos / static_cast<float>(n);
            st.meanVelocity = sumVel / static_cast<float>(n);
        }
        st.aliveCount = n;
        states[i] = st;
    }

    // ④ 决策者统一下令（下标对齐）
    std::vector<FleetOrder> orders(m_fleets.size());
    m_commander->issueOrders(states, world, dt, orders);

    // ⑤ 分发命令 + 解算阵位 + 建查表
    m_stationTable.assign(members.size(), Station{});
    m_hasStation.assign(members.size(), 0);
    for (std::size_t i = 0; i < m_fleets.size(); ++i) {
        Fleet& f = m_fleets[i];
        f.setOrder(orders[i]);
        f.updateStations();
        for (int idx : f.members()) {
            if (idx < 0 || idx >= static_cast<int>(m_stationTable.size())) continue;
            const Station* s = f.stationOf(idx);
            if (!s) continue;
            m_stationTable[idx] = *s;
            m_hasStation[idx]   = 1;
        }
    }
}

const Station* FleetForce::stationOf(int enemyIndex) const {
    if (enemyIndex < 0 || enemyIndex >= static_cast<int>(m_stationTable.size())) return nullptr;
    if (!m_hasStation[enemyIndex]) return nullptr;
    return &m_stationTable[enemyIndex];
}
