#pragma once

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

    // ── 热属性 (伤害结算) ──
    float eFail;             // 结构失效能 (MJ/kg), 用于热剥蚀
};

namespace Materials {

    // 装甲钢
    inline constexpr Material STEEL{
        "Steel",
        7800.f, 1.5e9f, 0.5f, 0.2f, 5100.f, 0.60f, 8.0e6f,
        1.2f
    };

    // 钨
    inline constexpr Material TUNGSTEN{
        "Tungsten",
        19300.f, 1.2e9f, 0.3f, 0.2f, 5220.f, 0.60f, 4.2e6f,
        0.9f
    };

    // 铝
    inline constexpr Material ALUMINUM{
        "Aluminum",
        2700.f, 0.5e9f, 0.6f, 0.2f, 5100.f, 0.60f, 1.1e7f,
        1.5f
    };

    // 钛
    inline constexpr Material TITANIUM{
        "Titanium",
        4500.f, 0.9e9f, 0.4f, 0.2f, 6100.f, 0.60f, 7.0e6f,
        1.8f
    };

} // namespace Materials

// 材料指针 → 显示名：表内材料直接返回其 name；未知/空指针回退 "Steel"
inline const char* materialNameStr(const Material* m) {
    return (m && m->name) ? m->name : "Steel";
}
