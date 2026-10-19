#pragma once
#include "Tank.h"
#include <SFML/System/Vector2.hpp>
#include <vector>

// ============================================================
// FluidSystem — 全舰流体分配总管
// ============================================================
// 所有子系统通过 FluidSystem 获取/消耗流体，不直接操作 Tank。
// 当前只有"抽取"(draw) 一条通路；补给/加油未接线（暂不做）。
// ============================================================
class FluidSystem {
public:
    // ── 质量分布聚合（本地系；只算存活罐 → 罐被毁则质量与位置同时退出）──
    //    全舰燃料求和的唯一实现，消费者不做任何比值换算。
    struct MassAggregate {
        float        mass    = 0.f;         // Σ current (kg)
        sf::Vector2f centroid{0.f, 0.f};    // 质量加权质心 (本地系)
        float        inertia = 0.f;         // Σ m_i·|r_i − centroid|²  (kg·m²)
    };

    int  addTank(FluidType type, float capacity_kg,
                 int priority = 0, float reserveFraction = 0.1f,
                 sf::Vector2f localPos = {0.f, 0.f});
    void bindTankModule(int id, ArmorSystem* armor, int moduleId);
    int  getTankCount() const { return static_cast<int>(m_tanks.size()); }

    // ---- 抽取 ----
    // 返回实际抽到的量 (kg)
    float draw(FluidType type, float amount_kg);

    float getTotal(FluidType type)     const;  // 存活罐总剩余量 (含 reserve; 被毁罐不计——燃料泄空)
    float getCapacity(FluidType type)  const;  // 设计总容量 (含被毁罐; = 初始最大值, 不缩水)

    MassAggregate getMassAggregate() const;

    float getTankCurrent(int id)  const;
    float getTankCapacity(int id) const;
    const Tank* getTank(int id)   const;

private:
    std::vector<Tank> m_tanks;

    static bool compareForDraw(const Tank& a, const Tank& b) {
        if (a.priority != b.priority)
            return a.priority < b.priority;
        return a.fillRatio() > b.fillRatio();
    }
};
