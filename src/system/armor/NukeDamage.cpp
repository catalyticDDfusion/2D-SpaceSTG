#include "NukeDamage.h"
#include "core/Constants.h"   // Const::PI / Const::TWO_PI
#include "ArmorSystem.h"
#include "ArmorCollision.h"
#include "AngleSweep.h"       // 角扫描线（尾焰/核弹共用）
#include <cmath>
#include <algorithm>
#include <array>

namespace NukeDamage {

// ============================================================
// 单条射线处理：命中第一片甲即结算（无穿透）
// ============================================================
// ★ 命中甲片只【报告】出来（outEvents），发不发粒子由调用方决定。
// ============================================================

int ApplyRay(ArmorSystem& armor, const Ray& ray,
             const int* cand, int nCand,
             AbsorbEvent* outEvents) {
    sf::Vector2f lp  = armor.WorldToLocal(ray.origin);
    sf::Vector2f lp2 = armor.WorldToLocal(ray.origin + ray.dir * ray.maxDist);
    sf::Vector2f lv  = lp2 - lp;

    struct Hit { float t; int idx; sf::Vector2f lp; };
    // ★ 栈上定长缓冲：避免每条射线堆分配（热路径，尾焰每帧上千条射线）。
    //   容量 64：角扫描候选 = 精确命中集合（典型 6~20），余量足够；截断会丢最近甲片。
    std::array<Hit, kMaxRayHits> hitBuf;
    int nHits = 0;
    const auto& plates = armor.GetPlates();
    if (cand) {
        // ★ 角区间扫描给出的候选：只测这个角度的活跃甲片，而不是全部 P 片
        //   （nRays×P → nRays×活跃数，尾焰路径实测 20× 以上）。
        for (int c = 0; c < nCand; ++c) {
            const int i = cand[c];
            if (plates[i].IsDestroyed()) continue;
            auto hr = LineSegmentIntersect(lp, lv, plates[i].localA, plates[i].localB);
            if (hr.hit && hr.time > 1e-6f && nHits < static_cast<int>(hitBuf.size()))
                hitBuf[nHits++] = {hr.time, i, hr.localPoint};
        }
    } else {
        for (int i = 0; i < static_cast<int>(plates.size()); ++i) {
            if (plates[i].IsDestroyed()) continue;
            auto hr = LineSegmentIntersect(lp, lv, plates[i].localA, plates[i].localB);
            if (hr.hit && hr.time > 1e-6f && nHits < static_cast<int>(hitBuf.size()))
                hitBuf[nHits++] = {hr.time, i, hr.localPoint};
        }
    }
    if (nHits == 0) return 0;

    std::sort(hitBuf.begin(), hitBuf.begin() + nHits,
        [](const Hit& a, const Hit& b) { return a.t < b.t; });

    float E_remain = ray.energy0;  // 剩余能量 (J)
    int   nOut     = 0;            // 已写入 outEvents 的条数

    for (int k = 0; k < nHits; ++k) {
        const auto& h = hitBuf[k];
        auto& plate = armor.GetPlates()[h.idx];
        if (plate.IsDestroyed()) continue;

        // 传播衰减 1/(2r)：能量随命中距离掉。propK=0（尾焰）→ 不衰减。
        //   r 沿射线量取 = t × maxDist。
        float E_deposit = E_remain;
        if (ray.propK > 0.f) {
            const float hitDist = h.t * ray.maxDist;
            if (hitDist > 1e-3f)
                E_deposit = E_remain * (ray.propK / hitDist);
        }

        // 按 tag 分流：热射线走升华热剥蚀；核爆走气化冲量（累计 + 阈值粉碎）。
        if (ray.thermal) {
            armor.AccumulateDamage(h.idx, E_deposit, ray.dir);
        } else {
            armor.DepositNuke(h.idx, E_deposit, ray.impulse0,
                              ray.dir, armor.LocalToWorld(h.lp));
        }
        // 无穿透：命中第一片甲即止（E_remain 递减为将来留白）
        float absorbed = E_remain;

        // 记录吸收事件（吸收量可忽略的不记，避免调用方为噪声做无用功）
        if (outEvents && E_deposit > 1.f && nOut < kMaxRayHits) {
            sf::Vector2f localCenter = (plate.localA + plate.localB) * 0.5f;
            outEvents[nOut++] = {armor.LocalToWorld(localCenter), E_deposit, plate.length};
        }

        if (plate.IsDestroyed()) {
            E_remain -= absorbed;
            // 模块摧毁统一入口（幂等：已毁模块直接返回）
            if (plate.moduleId >= 0)
                armor.DestroyModule(plate.moduleId);
        } else {
            E_remain = 0.f;
            break;
        }

        if (E_remain <= 0.f) break;
    }
    return nOut;
}

// ============================================================
// 公开: 核弹
// ============================================================

// 传播衰减系数：命中距离 r 处能量 = 携带能量 × kPropK / r。0.5 → 1/(2r)。
//   与扇区分配（E×Δθ/2π，Δθ 带一个 1/r）合起来 = 全向 1/r² 能流 E/(4πr²)（推导见 .h）。
constexpr float kPropK = 0.5f;

void ProcessNuke(sf::Vector2f origin, float yield_J,
                 float warheadMass_kg, float eta_kinetic,
                 const std::vector<ArmorSystem*>& targets) {
    // ★ 等离子冲量：口径已定，尚未接入任何消耗方（留白）。
    // I_plasma_total = warheadMass × v_debris，v_debris = √(2·yield·eta/warheadMass)
    // ∴ I_plasma_total = √(2 × yield × eta_kinetic × warheadMass)
    float I_plasma_total = std::sqrt(2.f * yield_J * eta_kinetic * warheadMass_kg);

    // 热辐射总能量（动能份额 η 走等离子冲量，不在射线里）
    float E_thermal = yield_J * (1.f - eta_kinetic);

    for (auto* armor : targets) {
        if (!armor) continue;

        // 扇区：瞄质心、盖整船、密度由甲片标准长度定（见 ArmorSystem::ComputeRayFan）
        ArmorSystem::RayFan fan = armor->ComputeRayFan(origin);
        if (fan.nRays <= 0) continue;

        // ★ 每条射线携带【它所占角度扇区的能量】：E × Δθ/2π —— 打空 = 那个
        //   方向真的没接到辐射，本该丢（不能先按立体角截获再把结果摊到整圈）。
        const float sectorFrac = fan.step / Const::TWO_PI;
        const float E_per_ray  = E_thermal      * sectorFrac;
        const float I_per_ray  = I_plasma_total * sectorFrac;

        // ── 候选集：角扫描线（与尾焰同款，见 AngleSweep.h）──
        //   整圈(span ≥ π)罕见（仅贴脸/内爆）→ 退回全扫描，避免环绕处理。
        const bool useSweep = fan.span < Const::PI;
        angleSweep::Sweep sweep;
        if (useSweep) {
            const sf::Vector2f lp = armor->WorldToLocal(origin);
            const sf::Vector2f bd = armor->WorldToLocal(
                origin + sf::Vector2f(std::cos(fan.baseAngle),
                                      std::sin(fan.baseAngle))) - lp;
            const float lbase = std::atan2(bd.y, bd.x);   // 刚体变换保角
            angleSweep::build(sweep, armor->GetPlates(), lp, lbase,
                              -fan.span * 0.5f, fan.span * 0.5f);
        }

        for (int i = 0; i < fan.nRays; ++i) {
            const float rel = -fan.span * 0.5f + fan.step * static_cast<float>(i);
            const float a   = fan.baseAngle + rel;
            sf::Vector2f d(std::cos(a), std::sin(a));
            const int* cand  = nullptr;
            int        nCand = 0;
            if (useSweep) {
                angleSweep::advance(sweep, rel);
                cand  = sweep.active.data();
                nCand = static_cast<int>(sweep.active.size());
            }
            Ray r{origin, d, fan.maxDist, E_per_ray, I_per_ray, kPropK};
            // 核爆不看吸收事件（无烧蚀粒子），只算伤害
            ApplyRay(*armor, r, cand, nCand, nullptr);
        }

        // 甲片损伤结算：模块失能判定（幂等）
        armor->FlushFrameImpulse();
        // 核爆冲量传出到船体（每甲片一次）+ 清零累计器
        armor->FlushNukeImpulse();
    }
}

} // namespace NukeDamage
