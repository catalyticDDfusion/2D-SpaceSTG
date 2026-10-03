#pragma once
#include "../../contract/Material.h"

// ============================================================
// ArmorFragmentation — 基于物理的破片/崩落/等离子体计算
// 模型：expel / spall / plasma（用户提供）
// ============================================================

namespace ArmorFrag {

// 特征碎片质量门槛 (0.5 g)：低于此值视为不产生有意义的碎片。
// ★ 物理侧(本文件 Compute 的 nFrag) 与生成侧(SolidImpact 采样丢弃) 共用同一口径。
inline constexpr float MIN_FRAG_MASS_KG = 5e-4f;

struct Input {
    float projMass_kg       = 0.f;
    float projDensity_kgpm3 = 7800.f;   // 弹丸密度 (默认钢)
    float projLength_m      = 0.f;
    float projRadius_m      = 0.f;
    float impactSpeed_mps   = 0.f;
    float plateThickness_m  = 0.f;      // 命中位置板厚
    const Material* material = nullptr;
};

struct Output {
    // Crater
    float craterDepth_m  = 0.f;
    float craterRadius_m = 0.f;
    bool  penetrated     = false;

    // Spall (仅未穿透时产生)
    bool  hasSpall        = false;
    float spallDepth_m    = 0.f;        // 层裂 scab 厚度 (出口面崩落深度)
    float spallRadius_m   = 0.f;        // 崩落半径
    float spallMass_kg    = 0.f;
    float spallVelocity_mps = 0.f;
    int   spallCount      = 0;
    float spallAngle_rad  = 0.f;        // 喷射半角

    // Ejecta 破片
    float ejectaMedianMass_kg  = 0.f;
    float ejectaVelocity_mps   = 0.f;
    int   ejectaCountForward   = 0;     // 前向 (反弹回射击者)
    int   ejectaCountBackward  = 0;     // 后向 (穿透后向内飞)
    float ejectaAngleForward_rad  = 0.f;
    float ejectaAngleBackward_rad = 0.f;
    float totalEjectaMass_kg   = 0.f;

    // 弹丸残余侵彻能力 (穿透后继续飞行)
    float exitLength_m         = 0.f;

    // 等离子体
    float plasmaEnergy_J   = 0.f;
    float plasmaImpulse_Ns = 0.f;

    // 撞击沉积热 (进甲片块级温度)
    float heat_J = 0.f;
};

/// 从撞击参数计算完整的破片/崩落/等离子体产出
Output Compute(const Input& in);

} // namespace ArmorFrag
