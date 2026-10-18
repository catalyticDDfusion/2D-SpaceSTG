#include "ArmorFragmentation.h"
#include "core/Constants.h"   // Const::PI
#include <cmath>
#include <algorithm>

namespace ArmorFrag {

// ============================================================
// 内部小工具
// ============================================================
namespace {

// 深度-半径等量扩张：从初孔 (rp,d) 增加 Δ 后的新增体积
//   V_add = (πΔ/3)(rp² + rp·R + R²), R = rp+Δ
float addEnergy(float rhoT, float eVapT, float rp, float delta) {
    if (delta <= 0.f) return 0.f;
    const float R = rp + delta;
    const float V = Const::PI * delta / 3.f * (rp * rp + rp * R + R * R);
    return rhoT * V * eVapT;
}

// 解 addEnergy(Δ)=E；若到底仍不够，返回 bottom（调用方再判水平扩张）
float blindDelta(float rhoT, float eVapT, float rp, float bottom, float E) {
    if (bottom <= 0.f || E <= 0.f) return 0.f;
    if (addEnergy(rhoT, eVapT, rp, bottom) <= E) return bottom;
    float lo = 0.f, hi = bottom;
    for (int i = 0; i < 40; ++i) {
        const float mid = 0.5f * (lo + hi);
        if (addEnergy(rhoT, eVapT, rp, mid) < E) lo = mid; else hi = mid;
    }
    return 0.5f * (lo + hi);
}

// 圆台套质量（圆台 − 圆柱）；h = 孔深，R = 孔半径
float coneMass(float rhoT, float h, float R, float tanS) {
    if (h <= 0.f) return 0.f;
    return rhoT * (Const::PI * h * h * R * tanS
                 + Const::PI * h * h * h / 3.f * tanS * tanS);
}

float safeSqrt(float x) { return std::sqrt(std::max(0.f, x)); }

} // namespace

// ============================================================
// 统一入口
// ============================================================
Output Compute(const Input& in) {
    Output out{};
    if (!in.material || in.impactSpeed_mps < 1.f) return out;
    if (in.projLength_m <= 0.f || in.projRadius_m <= 0.f || in.projMass_kg <= 0.f) return out;
    if (in.plateThickness_m <= 0.f) return out;

    const Material* mat  = in.material;
    const Material* pmat = in.projMaterial ? in.projMaterial : mat;
    const float rhoT = mat->density;
    const float rhoP = in.projDensity_kgpm3 > 0.f ? in.projDensity_kgpm3 : pmat->density;
    const float eVapT = std::max(1.f, mat->eVapor);
    const float eVapP = std::max(1.f, pmat->eVapor);
    const float v0    = std::max(1.f, mat->soundSpeed_mps);   // 新口径：v0 = 材料声速
    if (rhoT <= 0.f || rhoP <= 0.f) return out;

    const float t_block = in.plateThickness_m;
    const float t_plate = in.plateOriginalThickness_m > 0.f
                        ? in.plateOriginalThickness_m : t_block;
    const float cosA = std::clamp(std::abs(in.cosAngle), Cfg::COS_MIN, 1.f);
    const float t_eff = t_block / cosA;     // 穿深/残长/放能：甲块当前厚度
    const float h_plate = t_plate / cosA;   // 孔/圆台/等离子质量：甲片原始厚度（0.1 口径）

    const float L = in.projLength_m;
    const float rp = in.projRadius_m;
    const float m  = in.projMass_kg;
    const float v  = in.impactSpeed_mps;

    // ── 1. 穿深 / 残余 ──
    const float d = (rhoP * L / rhoT) * v0 / (v0 + v);
    const float L_req = t_eff * (rhoT / rhoP) * (v0 + v) / v0;
    const float Lp = L - L_req;
    const bool pen = (Lp > 0.f);

    const float E0 = 0.5f * m * v * v;
    const float m_res = pen ? std::max(0.f, m * Lp / L) : 0.f;
    const float E_res = 0.5f * m_res * v * v;
    const float E_dep = std::max(0.f, E0 - E_res);
    float Eh = Cfg::PHI * E_dep;
    const float Ek = (1.f - Cfg::PHI) * E_dep;

    // 热：默认 0；若要保留块温，从 Eh 里先扣
    const float E_heat = Cfg::HEAT_FRAC * E_dep;
    Eh = std::max(0.f, Eh - E_heat);
    out.heat_J = E_heat;

    out.penetrated = pen;

    // 气体账：板/弹分开记质量，最后按质量加权 vaporSpeed
    float plateGas = 0.f, projGas = 0.f, Egas = 0.f;
    const float vsT = mat->vaporSpeed_mps;
    const float vsP = pmat->vaporSpeed_mps;

    // 圆台/破片锥几何
    const float tanS = std::tan(Cfg::THETA_SLEEVE);

    // ========================================================
    // 2. 穿透分支
    // ========================================================
    if (pen) {
        // ── 2.1 冲塞（E_res）──
        const float m_plug = rhoT * Const::PI * rp * rp * t_eff;
        if (m_plug > 0.f && m_res > 0.f) {
            const float v_plug = 2.f * m_res / (m_res + m_plug) * v;
            const float E_plug = 0.5f * m_plug * v_plug * v_plug;
            const float v_res  = std::max(0.f, (m_res - m_plug) / (m_res + m_plug) * v);
            const float E_res_after = 0.5f * m_res * v_res * v_res;

            const float E_vap_plug = Cfg::PLUG_VAP_FRAC * m_plug * eVapT;
            if (E_plug >= E_vap_plug && E_vap_plug > 0.f) {
                // 50% 气化，剩余 50% 成为后向破片
                const float m_vap  = Cfg::PLUG_VAP_FRAC * m_plug;
                const float m_frag = m_plug - m_vap;
                const float E_frag = E_plug - E_vap_plug;
                plateGas += m_vap;
                if (m_frag > 0.f && E_frag > 0.f) {
                    out.plugMass_kg      = m_frag;
                    out.plugVelocity_mps = safeSqrt(2.f * E_frag / m_frag);
                }
            } else {
                out.plugMass_kg      = m_plug;
                out.plugVelocity_mps = v_plug;
            }
            out.plugAngle_rad = Cfg::THETA_CONE;

            // ── 2.2 残余弹体气化（Eh）──
            const float E_vap_res = m_res * eVapP;
            if (m_res > 0.f && Eh >= E_vap_res) {
                projGas += m_res;
                Eh -= E_vap_res;
                Egas += E_res_after;
                out.projectileVaporized = true;
            } else {
                out.residualLength_m = std::max(0.f, Lp);
                out.exitVelocity_mps = v_res;
                out.exitLength_m = (rhoT > 0.f)
                    ? std::max(0.f, Lp) * rhoP / rhoT : 0.f;
            }
        }

        // ── 2.3 扩孔（Eh）──
        const float h = h_plate;
        float R = rp;
        if (Eh > 0.f && rhoT * Const::PI * h * eVapT > 0.f) {
            R = safeSqrt(rp * rp + Eh / (rhoT * Const::PI * h * eVapT));
            const float cap = Cfg::CAP_RADIUS * h + rp;
            if (R > cap) R = cap;

            const float m_exp = rhoT * Const::PI * (R * R - rp * rp) * h;
            const float E_used = m_exp * eVapT;
            plateGas += m_exp;
            Egas += std::max(0.f, Eh - E_used);
        }
        out.holeRadius_m = R;
        out.holeDepth_m = h;
        out.holeDepthNormal_m = h * cosA;
        out.holeThrough = true;
        out.sleeveOuterRadius_m = R + h * tanS;

        // ── 2.4 破片锥（Ek）──
        const float m_cone = coneMass(rhoT, h, R, tanS);
        const float E_cone = Ek;
        const float R2 = out.sleeveOuterRadius_m;
        const float denom = R * R + R2 * R2;
        const float fracFront = (denom > 1e-12f) ? (R * R / denom) : 0.5f;
        out.coneMassFront_kg = m_cone * fracFront;
        out.coneMassBack_kg  = m_cone * (1.f - fracFront);
        out.coneVelocity_mps = (m_cone > 0.f) ? safeSqrt(2.f * E_cone / m_cone) : 0.f;
        out.coneAngle_rad = Cfg::THETA_CONE;
    }
    // ========================================================
    // 3. 未穿透分支
    // ========================================================
    else {
        // ── 3.1 初始盲孔 r_p×d（只气化这一段）──
        const float m_ch = rhoT * Const::PI * rp * rp * d;
        const float E_ch = m_ch * eVapT;
        if (E_ch > 0.f) {
            if (Eh >= E_ch) {
                plateGas += m_ch;
                Eh -= E_ch;
            } else {
                plateGas += Eh / eVapT;
                Eh = 0.f;
            }
        }

        const float bottom = h_plate - d;
        float R = rp;
        float h = d;
        bool through = false;

        if (bottom > 1e-9f) {
            const float E_bottom = addEnergy(rhoT, eVapT, rp, bottom);
            if (E_bottom <= Eh) {
                // 到底 → 水平扩张
                const float R_b = rp + bottom;
                plateGas += E_bottom / eVapT;
                Eh -= E_bottom;
                h = h_plate;
                R = R_b;
                if (Eh > 0.f && rhoT * Const::PI * h * eVapT > 0.f) {
                    R = safeSqrt(R_b * R_b + Eh / (rhoT * Const::PI * h * eVapT));
                    const float cap = Cfg::CAP_RADIUS * h + rp;
                    if (R > cap) R = cap;
                    const float m_h = rhoT * Const::PI * (R * R - R_b * R_b) * h;
                    const float E_used = m_h * eVapT;
                    plateGas += m_h;
                    Egas += std::max(0.f, Eh - E_used);
                }
                through = true;
            } else {
                // 盲孔：深度-半径等量
                const float delta = blindDelta(rhoT, eVapT, rp, bottom, Eh);
                R = rp + delta;
                h = d + delta;
                plateGas += Eh / eVapT;
                Eh = 0.f;
                through = false;
            }
        } else {
            through = true;
            h = h_plate;
            R = rp;
        }

        out.holeRadius_m = R;
        out.holeDepth_m = h;
        out.holeDepthNormal_m = h * cosA;
        out.holeThrough = through;
        out.sleeveOuterRadius_m = R + h * tanS;

        // ── 3.2 崩落（仅盲孔，double clamp）──
        float E_cone = Ek;
        if (!through) {
            const float kd = std::max(0.f, mat->kd);
            const float spallFactor = std::clamp(mat->spallFactor, 0.f, 1.f);
            const float tau = ((L + d) / v) * kd;
            const float h_spall = std::min(tau * v0 * spallFactor,
                                           Cfg::SPALL_CAP_FRAC * std::max(0.f, t_block - d));
            const float r_spall = rp + d * Cfg::THETA_SPALL;
            const float m_spall = rhoT * Const::PI * r_spall * r_spall * h_spall;

            const float J = m * v;
            const float sigma = (tau > 1e-12f && r_spall > 1e-9f)
                ? J / (tau * Const::PI * r_spall * r_spall) : 0.f;
            const float sigmaT = mat->tensile_Pa;   // 真实抗拉强度，不再由硬度折算

            if (h_spall > 0.f && m_spall > 0.f && sigmaT > 0.f && sigma >= sigmaT) {
                const float E_max = Cfg::SPALL_SHARE * Ek;
                const float v_energy = safeSqrt(2.f * E_max / m_spall);
                const float v_spall = std::min(v_energy, v0);   // 双重 clamp：能量 / 声速
                const float E_spall = 0.5f * m_spall * v_spall * v_spall;

                out.hasSpall = true;
                out.spallRadius_m = r_spall;
                out.spallDepth_m = h_spall;
                out.spallMass_kg = m_spall;
                out.spallVelocity_mps = v_spall;
                out.spallAngle_rad = std::atan(Cfg::SPALL_TANGENTIAL);
                E_cone = std::max(0.f, Ek - E_spall);
            }
        }

        // ── 3.3 破片锥（Ek 扣崩落）──
        const float m_cone = coneMass(rhoT, h, R, tanS);
        const float R2 = out.sleeveOuterRadius_m;
        const float denom = R * R + R2 * R2;
        const float fracFront = (denom > 1e-12f) ? (R * R / denom) : 0.5f;
        out.coneMassFront_kg = m_cone * fracFront * mat->spallFactor * 10.f;
        out.coneMassBack_kg  = m_cone * (1.f - fracFront);
        out.coneVelocity_mps = (m_cone > 0.f) ? safeSqrt(2.f * E_cone / m_cone) : 0.f;
        out.coneAngle_rad = Cfg::THETA_CONE;

        out.exitLength_m = 0.f;
        out.residualLength_m = 0.f;
        out.exitVelocity_mps = 0.f;
        out.projectileVaporized = false;
    }

    // ========================================================
    // 4. 气体冲量（原始 m·v；SolidImpact 再乘 0.1/0.5）
    // ========================================================
    const float m_gas = plateGas + projGas;
    out.gasMass_kg = m_gas;
    if (m_gas > 1e-9f) {
        const float vsMix = (plateGas * vsT + projGas * vsP) / m_gas;
        const float v_gas = safeSqrt(vsMix * vsMix + 2.f * std::max(0.f, Egas) / m_gas);
        out.plasmaImpulse_Ns = m_gas * v_gas;
    }

    return out;
}

} // namespace ArmorFrag
