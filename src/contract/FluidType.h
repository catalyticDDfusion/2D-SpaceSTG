#pragma once
#include <cstdint>

// ============================================================
// FluidType — 流体种类（内容词汇）
// ============================================================
enum class FluidType : uint8_t {
    Deut,     // 氘 (聚变燃料)
    H2O,      // 水 (推进剂/加力冷却)
};

// ============================================================
// 流体密度 (kg/m³)
// ============================================================
inline float FluidDensityKgM3(FluidType t) {
    switch (t) {
    case FluidType::Deut:    return 200.f;    // 液态氘（~200 kg/m³）
    case FluidType::H2O:     return 1000.f;   // 液态水
    }
    return 1000.f;
}
