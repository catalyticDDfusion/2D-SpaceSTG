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

    // 收集同类型 + 存活罐（★ 栈上定长缓冲，避免每帧堆分配；罐数级很小）
    std::array<int, 16> candBuf;
    int n = 0;
    for (int i = 0; i < static_cast<int>(m_tanks.size()); ++i) {
        if (m_tanks[i].type == type && m_tanks[i].active() && n < 16)
            candBuf[n++] = i;
    }

    // 排序: priority 升序, 同 priority fillRatio 降序 (满罐先抽)
    std::sort(candBuf.begin(), candBuf.begin() + n, [this](int a, int b) {
        return compareForDraw(m_tanks[a], m_tanks[b]);
    });

    float remaining = amount_kg;

    // ---- 第一轮: 正常消耗，保留 reserve ----
    for (int k = 0; k < n; ++k) {
        int idx = candBuf[k];
        float avail = m_tanks[idx].available();
        if (avail <= 0.f) continue;
        float take = (avail < remaining) ? avail : remaining;
        m_tanks[idx].current -= take;
        remaining -= take;
        if (remaining <= 0.f) break;
    }

    // ---- 第二轮: 保命兜底，突破 reserve ----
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

// ============================================================
// 查询
// ============================================================
float FluidSystem::getTotal(FluidType type) const {
    float sum = 0.f;
    for (const auto& t : m_tanks)
        if (t.type == type && t.active()) sum += t.current;  // 只算存活罐：被毁罐燃料视为泄空丢失
    return sum;
}

float FluidSystem::getCapacity(FluidType type) const {
    // ★ 全舰【设计总容量】= 初始最大值：不因罐被毁而缩水。
    //   配合 getTotal（只算存活罐）⇒ 分母固定、分子少一份，比例条显示的是"永久损失"，
    //   不会出现"罐死了分母跟着变小、比例反而回满"。
    float sum = 0.f;
    for (const auto& t : m_tanks)
        if (t.type == type) sum += t.capacity;
    return sum;
}

// 存活罐两遍求和：质量 + 一阶矩 → 质心，再二阶矩绕质心。
FluidSystem::MassAggregate FluidSystem::getMassAggregate() const {
    MassAggregate agg;
    for (const auto& t : m_tanks) {
        if (!t.active() || t.current <= 0.f) continue;
        agg.mass       += t.current;
        agg.centroid.x += t.current * t.localPos.x;
        agg.centroid.y += t.current * t.localPos.y;
    }
    if (agg.mass <= 0.f) return agg;              // 无存活燃料 → 全零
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
