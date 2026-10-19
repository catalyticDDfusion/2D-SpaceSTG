#include "FleetForce.h"

// ============================================================
// FleetForce — 装配与调度
// ============================================================

void FleetForce::clear() {
    m_fleets.clear();
    m_stationTable.clear();
    m_hasStation.clear();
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

void FleetForce::updateRoles(float /*dt*/) {
}

void FleetForce::update(const std::vector<FleetMemberInfo>& members,
                        const FleetWorld& world, float dt) {
    updateRoles(dt);

    for (Fleet& f : m_fleets) f.prune(members);

    if (!m_commander) {
        m_stationTable.clear();
        m_hasStation.clear();
        return;
    }

    std::vector<FleetState> states(m_fleets.size());
    for (std::size_t i = 0; i < m_fleets.size(); ++i) {
        const Fleet& f = m_fleets[i];
        FleetState st;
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
        states[i] = st;
    }

    std::vector<FleetOrder> orders(m_fleets.size());
    m_commander->issueOrders(states, world, dt, orders);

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
