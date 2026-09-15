#pragma once
#include <cstdint>
#include "../armor/ModuleLink.h"   // ModuleLink (模块健康门控储罐)
#include "core/Constants.h"         // Const::PI

// ============================================================
// FluidType — 流体种类
// ============================================================
enum class FluidType : uint8_t {
    Deut,     // 氘 (聚变燃料)
    H2O,      // 水 (推进剂/加力冷却)
};

// ============================================================
// 流体密度 + 储罐容积 —— 硬件定义容量
// ============================================================
// 储罐容量 = 胶囊体积(模块宽×长) × 密度，取代预制数值。
// ShipHardware::Build 装配时按模块几何推导；编辑器同样用它显示只读容量。
// ============================================================

inline float FluidDensityKgM3(FluidType t) {
    switch (t) {
    case FluidType::Deut:    return 200.f;    // 液态氘（~200 kg/m³）
    case FluidType::H2O:     return 1000.f;   // 液态水
    }
    return 1000.f;
}

// 胶囊体积 (m³)：两头半球(直径=宽 width) + 中间圆柱(长 length − 宽)。
// V = (w/2)³·4π/3 + (l−w)·π·(w/2)² ；矮罐 (l<w) 按纯球处理
inline float CapsuleVolumeM3(float width, float length) {
    const float r  = width * 0.5f;
    if (length < width) length = width;
    return r*r*r*(4.f/3.f)*Const::PI + (length - width)*Const::PI*r*r;
}

// 储罐容量 (kg) = 胶囊体积 × 密度。模块几何 hw/hh 为半宽半高。
inline float TankCapacityKg(float halfWidth, float halfHeight, FluidType fluid) {
    return CapsuleVolumeM3(halfWidth*2.f, halfHeight*2.f) * FluidDensityKgM3(fluid);
}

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
