#include "ArmorFragmentation.h"
#include "core/Constants.h"   // Const::PI
#include <cmath>
#include <algorithm>

namespace ArmorFrag {

// ============================================================
// 常数
// ============================================================
static constexpr float K   = 0.10f;     // 基准情景反算标定
static constexpr float MU  = 0.55f;     // 强度主导区指数

// ============================================================
// 强度主导 crater (Holsapple π-定理)
// ============================================================
static void computeCraterStrength(const Input& in, float& depth, float& radius) {
    const auto* s = in.material;
    if (!s || s->hardness_Pa <= 0.f || in.impactSpeed_mps < 1.f) {
        depth = 0.f; radius = 0.f;
        return;
    }

    float pi3 = (3.f * s->hardness_Pa)
              / (s->density * in.impactSpeed_mps * in.impactSpeed_mps);
    float piV = K * std::pow(pi3, -1.5f * MU);
    float vCrater = piV * in.projMass_kg / s->density;

    // 回转抛物体: V = (π/2)·r²·d = (π/2)·SF·r³
    float r = std::cbrt(2.f * vCrater / (Const::PI * s->SF));
    float d = s->SF * r;
    depth = d; radius = r;
}

// ============================================================
// 流体侵彻 crater
// ============================================================
static void computeCraterFluid(const Input& in, float& depth, float& radius) {
    const auto* s = in.material;
    if (!s) { depth = 0.f; radius = 0.f; return; }

    depth  = in.projLength_m * in.projDensity_kgpm3 / s->density;
    float vLim = std::min(in.impactSpeed_mps, s->soundSpeed_mps);
    radius = in.projRadius_m * std::min(1.5f * vLim / s->soundSpeed_mps, 3.0f);
}

// ============================================================
// 崩落计算
// ============================================================
static void computeSpall(const Input& in, float craterRadius,
                         float remainingThickness_m, Output& out) {
    const auto* s = in.material;
    if (!s || s->noSpall || remainingThickness_m <= 0.f) return;

    // 1. 背板质点速度: 冲击波指数衰减
    float decayLen = (in.projLength_m > 1e-6f) ? in.projLength_m : 1e-6f;
    float up = in.impactSpeed_mps * std::exp(-remainingThickness_m / decayLen);

    // 2. 反射拉伸应力 vs 动态层裂强度
    float sigmaPull  = s->density * s->soundSpeed_mps * up;
    float sigmaSpall = s->hardness_Pa * 2.f;
    if (sigmaPull <= sigmaSpall) return;

    // 3. 崩落厚度
    float stressRatio = sigmaPull / sigmaSpall;
    float dSpall = decayLen * std::log(stressRatio);
    float rOver  = std::clamp(dSpall / (remainingThickness_m * s->Rmax), 0.f, 1.f);
    float hSpall = rOver * remainingThickness_m * s->Rmax;

    // 4. 崩落半径
    float rBack  = in.projRadius_m + remainingThickness_m * 0.5f;
    float rSpall = std::max(rBack, craterRadius);

    // 5. 质量: πr²h 圆柱近似
    float mSpall = s->density * Const::PI * rSpall * rSpall * hSpall;

    // 6. 速度: 能量法, 崩落动能 ≤ 撞击能 10%
    float eImpact = 0.5f * in.projDensity_kgpm3 * Const::PI
                  * in.projRadius_m * in.projRadius_m
                  * in.projLength_m * in.impactSpeed_mps * in.impactSpeed_mps;
    float vMax   = (mSpall > 0.f) ? std::sqrt(2.f * eImpact * 0.10f / mSpall) : 0.f;
    float vSpall = (up < vMax) ? up : vMax;

    // 7. 碎片化: Grady-Kipp, 脆度越高碎片越小
    float lChar = rSpall * (1.f - s->brittleness);
    lChar = std::clamp(lChar, 0.001f, rSpall);
    float mFrag = s->density * lChar * lChar * lChar;
    // ★ 特征碎片质量 < MIN_FRAG_MASS_KG(0.5g)、或可用质量不足一枚 → 不产生崩落碎片
    int   nFrag = (mFrag >= MIN_FRAG_MASS_KG && mSpall > mFrag)
                ? static_cast<int>(std::round(mSpall / mFrag)) : 0;

    out.hasSpall        = true;
    out.spallDepth_m    = hSpall;
    out.spallRadius_m   = rSpall;
    out.spallMass_kg    = mSpall;
    out.spallVelocity_mps = vSpall;
    out.spallCount      = nFrag;
    out.spallAngle_rad  = std::atan2(rSpall, remainingThickness_m);
}

// ============================================================
// 破片 + 等离子体 计算
// ============================================================
static void computeEjecta(const Input& in, float craterDepth, float craterRadius,
                          bool penetrated, Output& out) {
    const auto* s = in.material;
    if (!s || s->density <= 0.f || s->soundSpeed_mps <= 0.f) return;

    // 弹坑体积（截断于板厚）与质量
    float tEff = std::min(craterDepth, in.plateThickness_m);
    float vCrater = Const::PI * craterRadius * craterRadius
                  * (tEff - tEff * tEff / (2.f * craterDepth));
    float mCrater = vCrater * s->density;

    // 撞击能 − 成坑功 = 可用能
    float eImpact = 0.5f * in.projDensity_kgpm3 * Const::PI
                  * in.projRadius_m * in.projRadius_m
                  * in.projLength_m * in.impactSpeed_mps * in.impactSpeed_mps;
    float eAvail = std::max(0.f, eImpact - s->hardness_Pa * vCrater);

    // 份额随归一速度 u ∈ [0,1]（0.5c→0，2c→1）：气体 0→80%，热(占剩余) 50%→20%
    float u = std::clamp((in.impactSpeed_mps / s->soundSpeed_mps - 0.5f) / 1.5f, 0.f, 1.f);
    float fGas  = 0.8f * u;
    float fHeat = (0.5f - 0.3f * u) * (1.f - fGas);
    float fFrag = 1.f - fGas - fHeat;

    float eGas  = fGas  * eAvail;
    float eHeat = fHeat * eAvail;
    float eFrag = fFrag * eAvail;

    // 气化质量：能量能气化的量，上限 80% 坑料；多余能量升温（进速度）
    float eVapor = (s->eVapor > 0.f) ? s->eVapor : 1.f;
    float mGas  = std::min(eGas / eVapor, 0.8f * mCrater);
    float mFrag = std::max(0.f, mCrater - mGas);

    float vBoil = (s->vaporSpeed_mps > 0.f) ? s->vaporSpeed_mps : 1000.f;
    float vGas  = (mGas > 0.f)
        ? std::sqrt(vBoil * vBoil + 2.f * std::max(0.f, eGas - mGas * eVapor) / mGas) : 0.f;
    float vFrag = (mFrag > 0.f) ? std::sqrt(2.f * eFrag / mFrag) : 0.f;

    // 宏观破片（Grady-Kipp）
    float lChar = craterRadius * (1.f - s->brittleness);
    lChar = std::clamp(lChar, 0.001f, craterRadius);
    float mMedian = s->density * lChar * lChar * lChar;
    int nFrag = (mMedian >= MIN_FRAG_MASS_KG && mFrag > mMedian)
              ? static_cast<int>(std::round(mFrag / mMedian)) : 0;

    if (penetrated) {
        out.ejectaCountForward  = nFrag / 4;
        out.ejectaCountBackward = nFrag - nFrag / 4;
    } else {
        out.ejectaCountForward  = nFrag;
        out.ejectaCountBackward = 0;
    }

    out.ejectaMedianMass_kg   = mMedian;
    out.ejectaVelocity_mps    = vFrag;
    out.ejectaAngleForward_rad = std::atan2(craterRadius, craterDepth);
    out.ejectaAngleBackward_rad = std::min(Const::PI / 3.f,
        vFrag / std::max(s->soundSpeed_mps, 1.f));
    out.totalEjectaMass_kg    = mFrag;

    out.plasmaEnergy_J   = mGas * eVapor;   // 气化潜热
    out.plasmaImpulse_Ns = mGas * vGas;     // 气化冲量（沸点均速 + 多余能量升温）
    out.heat_J           = eHeat;

    // 弹丸残余出射长度（面密度对消 + 速度修正）
    {
        float velCorr   = std::max(1.0f, 2.0f * in.impactSpeed_mps / s->soundSpeed_mps);
        float arealProj = in.projLength_m * in.projDensity_kgpm3;
        float arealPlate = in.plateThickness_m * s->density * velCorr;
        out.exitLength_m = std::max(0.0f, (arealProj - arealPlate) / s->density);
    }
}

// ============================================================
// 统一入口
// ============================================================
Output Compute(const Input& in) {
    Output out{};

    if (!in.material || in.impactSpeed_mps < 1.f || in.plateThickness_m <= 0.f)
        return out;

    // ── Crater (强度 + 流体混合) ──
    float strDepth, strRadius;
    computeCraterStrength(in, strDepth, strRadius);

    float fluDepth, fluRadius;
    computeCraterFluid(in, fluDepth, fluRadius);

    float vRatio = in.impactSpeed_mps / std::max(in.material->soundSpeed_mps, 1.f);
    float t = std::clamp(vRatio - 0.75f, 0.f, 1.f);
    out.craterDepth_m  = fluDepth * (1.f - t) + strDepth * t;
    out.craterRadius_m = fluRadius * (1.f - t) + strRadius * t;

    // ── 穿透判断 ──
    out.penetrated = (out.craterDepth_m > in.plateThickness_m);

    // ── 崩落 (未穿透时) ──
    if (!out.penetrated) {
        float remaining = std::max(0.f, in.plateThickness_m - out.craterDepth_m);
        computeSpall(in, out.craterRadius_m, remaining, out);
    }

    // ── 破片 + 等离子体 ──
    computeEjecta(in, out.craterDepth_m, out.craterRadius_m, out.penetrated, out);

    return out;
}

} // namespace ArmorFrag
