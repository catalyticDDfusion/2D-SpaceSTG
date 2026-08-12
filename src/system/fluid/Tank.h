#pragma once
#include <cstdint>
#include "../armor/ModuleLink.h"   // ModuleLink (模块健康门控储罐)

// ============================================================
// FluidType — 流体种类
// ============================================================
enum class FluidType : uint8_t {
    Deut,     // 氘 (聚变燃料)
    H2O,      // 水 (推进剂/加力冷却)
    Coolant,  // 冷却剂 (未来: 主动冷却)
};

// 前向声明
class Tank;

// 内联: Tank 数据结构
struct Tank {
    FluidType type       = FluidType::Deut;
    float     capacity   = 0.f;    // kg
    float     current    = 0.f;    // kg
    float     reserve    = 0.f;    // kg (应急保留)
    int       priority   = 0;      // 0=优先消耗, 1=常规, 2=应急储备
    bool      isAlive    = true;   // 手动失能 (模块损伤)
    ModuleLink module;             // 所属储罐模块 (DeutTank/H2OTank), 绑定后摧毁 → 停用

    Tank() = default;
    Tank(FluidType t, float cap, int pri = 0, float reserveFrac = 0.1f)
        : type(t), capacity(cap), current(cap)
        , reserve(cap * reserveFrac), priority(pri) {}

    // 有效存活 = 手动开关 && (未绑定模块 || 模块未摧毁)
    bool active() const {
        return isAlive && module.alive();
    }

    float available() const {
        if (!active()) return 0.f;
        float a = current - reserve;
        return (a > 0.f) ? a : 0.f;
    }

    float fillRatio() const {
        if (capacity <= 0.f) return 0.f;
        float avail = available();
        float capAvail = capacity - reserve;
        return (capAvail > 0.f) ? avail / capAvail : 0.f;
    }

    bool isEmpty()      const { return current <= 0.f; }
    bool isBelowReserve() const { return current <= reserve; }

    float spend(float amount) {
        if (!active()) return 0.f;
        float take = (amount < current) ? amount : current;
        current -= take;
        return take;
    }

    void reload(float amount) {
        current += amount;
        if (current > capacity) current = capacity;
    }

    void reloadFull() { current = capacity; }
};
