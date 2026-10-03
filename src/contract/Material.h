#pragma once
#include "core/Constants.h"   // Const::PI

// ============================================================
// Material.h — 均质材料常量表
// ============================================================
// 所有物理计算 (crater/spall/ejecta/伤害结算) 统一引用此表。
// 弹丸和甲板共用同一套 Material，无复合材料包装层。
// 需要复合材料性能 → 定义一种新材料即可。
// ============================================================

struct Material {
    const char* name;

    // ── 物理属性 (crater/spall/ejecta 计算) ──
    float density;           // kg/m³
    float hardness_Pa;       // 压缩强度 (Pa)
    float brittleness;       // 0~1 脆度 (1=粉尘, 0=整块崩落)
    float Rmax;              // 最大崩落比 (占剩余厚度的比例)
    float soundSpeed_mps;    // 材料声速 (m/s)
    float SF;                // crater 形状因子 depth/radius
    float eVapor;            // 蒸发能 (J/kg), 0=不蒸发
    float vaporSpeed_mps;    // 气化热均速 (沸点理想气体, 气化冲量用)
    float specificHeat;      // 比热容 (J/(kg·K), 块级温度用)
    float meltTemp;          // 熔点/失效温度 (K)

    // ── 热属性 (伤害结算) ──
    float eFail;             // 结构失效能 (MJ/kg), 用于热剥蚀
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
        7800.f, 1.5e9f, 0.5f, 0.2f, 5100.f, 0.60f, 8.0e6f,
        1000.f, 450.f, 1700.f,
        1.2f
    };

    // 钨
    inline constexpr Material TUNGSTEN{
        "Tungsten",
        19300.f, 1.2e9f, 0.3f, 0.2f, 5220.f, 0.60f, 4.2e6f,
        800.f, 134.f, 3695.f,
        0.9f
    };

    // 铝
    inline constexpr Material ALUMINUM{
        "Aluminum",
        2700.f, 0.5e9f, 0.6f, 0.2f, 5100.f, 0.60f, 1.1e7f,
        1500.f, 900.f, 933.f,
        1.5f
    };

    // 钛
    inline constexpr Material TITANIUM{
        "Titanium",
        4500.f, 0.9e9f, 0.4f, 0.2f, 6100.f, 0.60f, 7.0e6f,
        1250.f, 520.f, 1941.f,
        1.8f
    };

} // namespace Materials

// 材料指针 → 显示名：表内材料直接返回其 name；未知/空指针回退 "Steel"
inline const char* materialNameStr(const Material* m) {
    return (m && m->name) ? m->name : "Steel";
}
