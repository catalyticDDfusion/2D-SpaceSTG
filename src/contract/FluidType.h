#pragma once
#include <cstdint>

// ============================================================
// FluidType — 流体种类（内容词汇）
// ============================================================
// ★ 从 system/fluid/Tank.h 拆出：本枚举是【配置里写的东西】
//   （ShipConfig → TankDef.fluid 存它、ModFields 编辑它），而 Tank 是运行时的
//   流体容器。二者同处一头会让 content 层被迫依赖 system/fluid/。
// ============================================================
enum class FluidType : uint8_t {
    Deut,     // 氘 (聚变燃料)
    H2O,      // 水 (推进剂/加力冷却)
};

// ============================================================
// 流体密度 (kg/m³)
// ============================================================
// 密度是【流体种类自身的属性】，不是储罐的属性 —— 所以跟枚举放一起，
// 而不是跟 TankCapacityKg 那些储罐几何公式放一起。
inline float FluidDensityKgM3(FluidType t) {
    switch (t) {
    case FluidType::Deut:    return 200.f;    // 液态氘（~200 kg/m³）
    case FluidType::H2O:     return 1000.f;   // 液态水
    }
    return 1000.f;
}
