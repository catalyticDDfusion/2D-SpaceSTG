#include "FleetForce.h"

// ============================================================
// FleetForce — 装配与调度
// ============================================================

void FleetForce::clear() {
    m_fleets.clear();
    // 决策者不随世界重建销毁：它是策略对象，跨关卡保留（当前也无可设的具体实现）。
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
// 保留为独立函数：将来把"何时改、改成什么"填进来即可，调用点已在 update() 里。
void FleetForce::updateRoles(float /*dt*/) {
}

void FleetForce::update(float dt) {
    // ① 职能变更（预留 seam）
    updateRoles(dt);

    // ② 决策者统一下令 → 按【下标对齐】分发给各舰队
    if (!m_commander) return;

    const std::vector<FleetOrder> orders = m_commander->issueOrders(m_fleets, dt);
    const std::size_t n = (m_fleets.size() < orders.size()) ? m_fleets.size() : orders.size();
    for (std::size_t i = 0; i < n; ++i) {
        m_fleets[i].setOrder(orders[i]);
    }
}
