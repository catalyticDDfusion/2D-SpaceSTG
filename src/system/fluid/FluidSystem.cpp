#include "FluidSystem.h"
#include <algorithm>
#include <cmath>

// ============================================================
// 储罐注册
// ============================================================
int FluidSystem::addTank(FluidType type, float capacity_kg,
                          int priority, float reserveFraction) {
    m_tanks.emplace_back(type, capacity_kg, priority, reserveFraction);
    return static_cast<int>(m_tanks.size()) - 1;
}

void FluidSystem::setTankAlive(int id, bool alive) {
    if (id >= 0 && id < static_cast<int>(m_tanks.size()))
        m_tanks[id].isAlive = alive;
}

// ============================================================
// 抽取 — 两轮分配算法
// ============================================================
float FluidSystem::draw(FluidType type, float amount_kg) {
    if (amount_kg <= 0.f) return 0.f;

    // 收集同类型 + 存活罐
    std::vector<int> candidates;
    for (int i = 0; i < static_cast<int>(m_tanks.size()); ++i) {
        if (m_tanks[i].type == type && m_tanks[i].isAlive)
            candidates.push_back(i);
    }

    // 排序: priority 升序, 同 priority fillRatio 降序 (满罐先抽)
    std::sort(candidates.begin(), candidates.end(), [this](int a, int b) {
        return compareForDraw(m_tanks[a], m_tanks[b]);
    });

    float remaining = amount_kg;

    // ---- 第一轮: 正常消耗，保留 reserve ----
    for (int idx : candidates) {
        float avail = m_tanks[idx].available();
        if (avail <= 0.f) continue;
        float take = (avail < remaining) ? avail : remaining;
        m_tanks[idx].current -= take;
        remaining -= take;
        if (remaining <= 0.f) break;
    }

    // ---- 第二轮: 保命兜底，突破 reserve ----
    if (remaining > 0.f) {
        for (int idx : candidates) {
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

// ============================================================
// 补给 — 对称算法
// ============================================================
float FluidSystem::reload(FluidType type, float amount_kg) {
    if (amount_kg <= 0.f) return 0.f;

    std::vector<int> candidates;
    for (int i = 0; i < static_cast<int>(m_tanks.size()); ++i) {
        if (m_tanks[i].type == type && m_tanks[i].isAlive)
            candidates.push_back(i);
    }

    // 排序: priority 降序, 空罐优先补满
    std::sort(candidates.begin(), candidates.end(), [this](int a, int b) {
        return compareForReload(m_tanks[a], m_tanks[b]);
    });

    float remaining = amount_kg;
    for (int idx : candidates) {
        float space = m_tanks[idx].capacity - m_tanks[idx].current;
        if (space <= 0.f) continue;
        float take = (space < remaining) ? space : remaining;
        m_tanks[idx].current += take;
        remaining -= take;
        if (remaining <= 0.f) break;
    }

    return amount_kg - remaining;
}

void FluidSystem::reloadAll() {
    for (auto& t : m_tanks)
        t.reloadFull();
}

// ============================================================
// 查询
// ============================================================
float FluidSystem::getTotal(FluidType type) const {
    float sum = 0.f;
    for (const auto& t : m_tanks)
        if (t.type == type) sum += t.current;
    return sum;
}

float FluidSystem::getAvailable(FluidType type) const {
    float sum = 0.f;
    for (const auto& t : m_tanks)
        if (t.type == type) sum += t.available();
    return sum;
}

float FluidSystem::getCapacity(FluidType type) const {
    float sum = 0.f;
    for (const auto& t : m_tanks)
        if (t.type == type) sum += t.capacity;
    return sum;
}

bool FluidSystem::isLow(FluidType type) const {
    for (const auto& t : m_tanks) {
        if (t.type == type && t.isAlive && !t.isBelowReserve())
            return false;  // 至少有一个罐在 reserve 之上
    }
    return true;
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

void FluidSystem::reset() {
    for (auto& t : m_tanks)
        t.reloadFull();
}
