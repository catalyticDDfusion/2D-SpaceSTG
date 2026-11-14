#include "FluidSystem.h"
#include <algorithm>
#include <array>

// ============================================================
// 储罐注册
// ============================================================
int FluidSystem::addTank(FluidType type, float capacity_kg,
                          int priority, float reserveFraction,
                          sf::Vector2f localPos) {
    m_tanks.emplace_back(type, capacity_kg, priority, reserveFraction, localPos);
    return static_cast<int>(m_tanks.size()) - 1;
}

void FluidSystem::bindTankModule(int id, ArmorSystem* armor, int moduleId) {
    if (id >= 0 && id < static_cast<int>(m_tanks.size()))
        m_tanks[id].module.bind(armor, moduleId);
}

// ============================================================
// 抽取 — 两轮分配算法
// ============================================================
float FluidSystem::draw(FluidType type, float amount_kg) {
    if (amount_kg <= 0.f) return 0.f;

    std::array<int, 16> candBuf;
    int n = 0;
    for (int i = 0; i < static_cast<int>(m_tanks.size()); ++i) {
        if (m_tanks[i].type == type && m_tanks[i].active() && n < 16)
            candBuf[n++] = i;
    }

    std::sort(candBuf.begin(), candBuf.begin() + n, [this](int a, int b) {
        return compareForDraw(m_tanks[a], m_tanks[b]);
    });

    float remaining = amount_kg;

    for (int k = 0; k < n; ++k) {
        int idx = candBuf[k];
        float avail = m_tanks[idx].available();
        if (avail <= 0.f) continue;
        float take = (avail < remaining) ? avail : remaining;
        m_tanks[idx].current -= take;
        remaining -= take;
        if (remaining <= 0.f) break;
    }

    if (remaining > 0.f) {
        for (int k = 0; k < n; ++k) {
            int idx = candBuf[k];
            float avail = m_tanks[idx].current;  // 不保留 reserve
            if (avail <= 0.f) continue;
            float take = (avail < remaining) ? avail : remaining;
            m_tanks[idx].current -= take;
            remaining -= take;
            if (remaining <= 0.f) break;
        }
    }

    return amount_kg - remaining;
}

float FluidSystem::getTotal(FluidType type) const {
    float sum = 0.f;
    for (const auto& t : m_tanks)
        if (t.type == type && t.active()) sum += t.current;  // 只算存活罐：被毁罐燃料视为泄空丢失
    return sum;
}

float FluidSystem::getCapacity(FluidType type) const {
    float sum = 0.f;
    for (const auto& t : m_tanks)
        if (t.type == type) sum += t.capacity;
    return sum;
}

FluidSystem::MassAggregate FluidSystem::getMassAggregate() const {
    MassAggregate agg;
    for (const auto& t : m_tanks) {
        if (!t.active() || t.current <= 0.f) continue;
        agg.mass       += t.current;
        agg.centroid.x += t.current * t.localPos.x;
        agg.centroid.y += t.current * t.localPos.y;
    }
    if (agg.mass <= 0.f) return agg;
    agg.centroid.x /= agg.mass;
    agg.centroid.y /= agg.mass;
    for (const auto& t : m_tanks) {
        if (!t.active() || t.current <= 0.f) continue;
        const float dx = t.localPos.x - agg.centroid.x;
        const float dy = t.localPos.y - agg.centroid.y;
        agg.inertia += t.current * (dx * dx + dy * dy);
    }
    return agg;
}

float FluidSystem::getTankCurrent(int id) const {
    if (id < 0 || id >= static_cast<int>(m_tanks.size())) return 0.f;
    return m_tanks[id].current;
}

float FluidSystem::getTankCapacity(int id) const {
    if (id < 0 || id >= static_cast<int>(m_tanks.size())) return 0.f;
    return m_tanks[id].capacity;
}

const Tank* FluidSystem::getTank(int id) const {
    if (id < 0 || id >= static_cast<int>(m_tanks.size())) return nullptr;
    return &m_tanks[id];
}
