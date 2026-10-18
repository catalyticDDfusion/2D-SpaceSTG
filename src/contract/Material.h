#pragma once
#include "core/Constants.h"   // Const::PI

// ============================================================
// Material.h — 均质材料常量表
// ============================================================
// 所有物理计算 (穿深/扩孔/崩落/气体/核爆超压) 统一引用此表。
// 弹丸和甲板共用同一套 Material，无复合材料包装层。
// 需要复合材料性能 → 定义一种新材料即可。
// ============================================================

struct Material {
    const char* name;

    // ── 物理属性 ──
    float density;           // kg/m³
    // 核爆超压阈值：单位体积冲量 (N·s/m³)，完全手动填。
    float overpressureQ;
    float soundSpeed_mps;    // 材料声速 (m/s) = 新模型的 v0
    float eVapor;            // 气化/升华能 (J/kg)
    float vaporSpeed_mps;    // 气化热均速 (沸点理想气体, 气化冲量用)
    float specificHeat;      // 比热容 (J/(kg·K), 块级温度用)
    float meltTemp;          // 熔点/失效温度 (K)
    float eFail;             // 结构失效能 (MJ/kg), 用于热剥蚀
    float kd = 0.01f;          // 崩落时标系数（冲击波随厚度衰减；1 = 不额外缩放）
    float tensile_Pa = 0.f;
    float spallFactor = 1.f; // 崩落厚度修正；0 = 完全不崩落（如 UHMWPE）
};

// ============================================================
// 投射物圆柱质量（唯一实现）
// ============================================================
// m = ρ·π·r²·L。弹种定义(AmmoType::GetMass)、运行时弹丸(Bullet::GetMass)、
// 命中结算(SolidImpact) 都引用本函数，避免同一公式三处各写一遍。
inline float CylinderMassKg(float density_kgpm3, float radius_m, float length_m) {
    return density_kgpm3 * Const::PI * radius_m * radius_m * length_m;
}

namespace Materials {

    // 装甲钢
    inline constexpr Material STEEL{
        "Steel",
        7800.f, 3000000.f, 5100.f, 8.0e6f, 1000.f, 450.f, 1700.f, 1.2f,
        1.f, 1.0e9f, 0.05f
    };

    // 钨
    inline constexpr Material TUNGSTEN{
        "Tungsten",
        19300.f, 2000000.f, 5220.f, 4.2e6f, 800.f, 134.f, 3695.f, 0.9f,
        1.f, 0.9e9f, 0.1f
    };

    // 铝
    inline constexpr Material ALUMINUM{
        "Aluminum",
        2700.f, 1000000.f, 5100.f, 1.1e7f, 1500.f, 900.f, 933.f, 1.5f,
        1.f, 0.45e9f, 0.05f
    };

    // 钛
    inline constexpr Material TITANIUM{
        "Titanium",
        4500.f, 2000000.f, 6100.f, 7.0e6f, 1250.f, 520.f, 1941.f, 1.8f,
        1.f, 0.95e9f, 0.05f
    };

    // 增强碳碳 (Carbon-Carbon composite)：耐高温、升华能大
    inline constexpr Material CC_COMPOSITE{
        "CC_composite",
        1800.f, 8000000.f, 4800.f, 2.4e7f, 2600.f, 1300.f, 3400.f, 5.0f,
        1.f, 0.25e9f, 0.f
    };

    // 超高分子量聚乙烯纤维：韧性极高、完全不崩落
    inline constexpr Material UHMWPE{
        "UHMWPE",
        970.f, 5000000.f, 2500.f, 2.0e6f, 700.f, 1900.f, 600.f, 0.5f,
        1.f, 4.0e9f, 0.f
    };

} // namespace Materials

// 材料指针 → 显示名：表内材料直接返回其 name；未知/空指针回退 "Steel"
inline const char* materialNameStr(const Material* m) {
    return (m && m->name) ? m->name : "Steel";
}
