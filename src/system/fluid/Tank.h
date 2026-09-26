#pragma once
#include <SFML/System/Vector2.hpp>
#include "../armor/ModuleLink.h"          // ModuleLink (模块健康门控储罐)
#include "../../contract/FluidType.h"     // FluidType, FluidDensityKgM3
#include "core/Constants.h"               // Const::PI

// ============================================================
// 储罐几何 —— 硬件定义容量
// ============================================================
// 储罐容量 = 胶囊体积(模块宽×长) × 密度（唯一推导式；配置里没有容量键）。
// ShipHardware::Build 装配时按模块几何推导；编辑器同样用它显示只读容量。
// （FluidType / FluidDensityKgM3 已拆到 contract/FluidType.h —— 那两个是
//   配置里写的词汇，本文件剩下的都是"储罐怎么算"的几何。）
// ============================================================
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

// 并排罐组：相邻两罐的【间隙】(m) —— 罐心间距 = 单罐宽 + 本值（两罐不贴在一起）。
// 用户定（2026-09-26）。只影响展开时的中心偏移，不影响容量（容量口径见 RackVoidFactor）。
inline constexpr float kTankRackGap_m = 0.05f;

// 并排罐组的【虚空容积系数】：同一外廓里并排 N 个罐，罐身之间的空隙/角落容积在
// 2D 排布（画的是一排圆罐）里算不进去，用它把损失补回来 —— 每个罐各乘一份。
// N 越大排得越密、补偿越多；N=1（单罐）恒为 1 ⇒ 旧行为逐位不变。
// 上限 kTankRackMax 见 ShipConfig.h（配置词汇那边管"能写几"，这里管"怎么折算"）。
inline float RackVoidFactor(int rack) {
    switch (rack) {
        case 2:  return 1.5f;          // 3/2
        case 3:  return 7.f / 3.f;
        case 4:  return 3.5f;          // 7/2
        default: return 1.f;           // 1（及越界兜底 → 不修正）
    }
}

// Tank — 单个储罐的运行时状态
struct Tank {
    FluidType type       = FluidType::Deut;
    float     capacity   = 0.f;    // kg
    float     current    = 0.f;    // kg
    float     reserve    = 0.f;    // kg (应急保留)
    int       priority   = 0;      // 0=优先消耗, 1=常规, 2=应急储备
    ModuleLink module;             // 所属储罐模块, 绑定后摧毁 → 停用
    // 罐心（装甲本地系，船头=-y）；质量分布求和用 —— 罐被毁则它与质量一起退出
    sf::Vector2f localPos{0.f, 0.f};

    Tank() = default;
    Tank(FluidType t, float cap, int pri = 0, float reserveFrac = 0.1f,
         sf::Vector2f pos = {0.f, 0.f})
        : type(t), capacity(cap), current(cap)
        , reserve(cap * reserveFrac), priority(pri), localPos(pos) {}

    // 存活 = 未绑定模块 || 模块未摧毁 —— 罐"停用"的唯一来源（模块绑定）
    bool active() const { return module.alive(); }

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
};
