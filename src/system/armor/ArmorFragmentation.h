#pragma once
#include "../../contract/Material.h"

// ============================================================
// ArmorFragmentation — 动能命中：穿深/扩孔/崩落/破片锥/气体
// ============================================================
// 2026-10 新口径（用户定）：
//   ① 能量闭合：E0 = E_dep + E_res
//        E_dep = 被消耗弹体质量的动能 → Eh(0.9)/Ek(0.1)
//        E_res = 残余弹体动能 → 冲塞/后向破片
//      v0 直接用材料声速。
//   ② 未穿透分支只气化“初始盲孔 r_p×d”，不再预垫贯穿全板的通道。
//   ③ 圆台套高度 = 实际孔深 h；小端 R、大端 R + h·tanθ_s；盲孔就套盲孔。
//   ④ 破片数 5-20 随机；每片等质量；速度分布按总动能归一。
//   ⑤ 崩落双重 clamp：能量比例 kSpallShare·Ek + v0（声速），取小者。
// ============================================================

namespace ArmorFrag {

// 特征碎片质量门槛 (0.5 g)：低于此值视为不产生有意义的碎片。
inline constexpr float MIN_FRAG_MASS_KG = 5e-4f;

namespace Cfg {
    // ★ 所有可调常数集中在此：改平衡只改这里。
    inline constexpr float PHI              = 0.9f;      // 内能占比
    inline constexpr float COS_MIN          = 0.1f;      // t_eff 的 cos 下限（84°）
    inline constexpr float CAP_RADIUS       = 10.f;      // R ≤ 10h + r_p
    inline constexpr float PLUG_VAP_FRAC    = 0.5f;      // 冲塞气化质量比例
    inline constexpr float SPALL_SHARE      = 0.1f;      // 崩落最多占 Ek 的比例
    inline constexpr float SPALL_CAP_FRAC   = 0.5f;      // h_spall ≤ 剩余厚度/2
    inline constexpr float SPALL_TANGENTIAL = 0.3f;      // 崩落切向分量上限
    inline constexpr float THETA_SLEEVE     = 0.3f;// 圆台斜边，rad
    inline constexpr float THETA_CONE       = 0.3f;// 破片锥 1σ ,同上
    inline constexpr float THETA_SPALL      = 0.5235988f;// 崩落半径增长 30°
    inline constexpr int   N_FRAG_MIN       = 4;
    inline constexpr int   N_FRAG_MAX       = 8;
    inline constexpr float VEL_SIGMA        = 0.5f;      // 破片速度 1σ / 均值
    inline constexpr float HEAT_FRAC        = 0.f;       // 暂不处理热
}

struct Input {
    float projMass_kg          = 0.f;
    float projDensity_kgpm3    = 7800.f;
    float projLength_m         = 0.f;
    float projRadius_m         = 0.f;
    float impactSpeed_mps      = 0.f;   // 相对速率
    float plateThickness_m     = 0.f;   // 甲块当前剩余厚度（穿深对比）
    float plateOriginalThickness_m = 0.f; // 甲片原始厚度（孔/锥几何）
    float cosAngle             = 1.f;   // |cos(相对速度, 甲片法向)|
    const Material* material     = nullptr; // 甲片
    const Material* projMaterial = nullptr; // 弹体
};

struct Output {
    // ── 孔 / 圆台 ──
    bool  penetrated       = false;  // d ≥ t_eff（分支）
    bool  holeThrough      = false;  // 孔是否打穿甲块
    float holeRadius_m     = 0.f;    // R
    float holeDepth_m      = 0.f;    // h（沿弹道）
    float holeDepthNormal_m = 0.f;   // h·cos（沿甲片法向，供侵蚀）
    float sleeveOuterRadius_m = 0.f; // R2 = R + h·tanθ_s

    // ── 冲塞（穿透）──
    float plugMass_kg      = 0.f;
    float plugVelocity_mps = 0.f;
    float plugAngle_rad    = 0.f;

    // ── 破片锥（前/后）──
    float coneMassFront_kg = 0.f;
    float coneMassBack_kg  = 0.f;
    float coneVelocity_mps = 0.f;
    float coneAngle_rad    = 0.f;    // θ_c (1σ)

    // ── 崩落（未穿透盲孔）──
    bool  hasSpall         = false;
    float spallRadius_m    = 0.f;
    float spallDepth_m     = 0.f;
    float spallMass_kg     = 0.f;
    float spallVelocity_mps = 0.f;
    float spallAngle_rad   = 0.f;

    // ── 气体 / 热 ──
    float gasMass_kg       = 0.f;
    float plasmaImpulse_Ns = 0.f;    // 原始 m·v；调用方再乘 0.1/0.5 阻尼
    float heat_J           = 0.f;

    // ── 残余弹体 ──
    float exitLength_m     = 0.f;    // 装甲材料等效长度（沿用 Bullet::ApplyPenetration）
    float residualLength_m = 0.f;    // 弹体材料长度 L'
    float exitVelocity_mps = 0.f;    // v_res'
    bool  projectileVaporized = false;
};

/// 从撞击参数计算完整的穿深/扩孔/崩落/破片/气体
Output Compute(const Input& in);

} // namespace ArmorFrag
