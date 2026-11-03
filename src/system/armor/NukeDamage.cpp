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
// 单条射线处理
// ============================================================
// 热射线：命中第一片甲即沉积（保持原行为）。
// 核爆射线：按面密度透射率逐片穿透；能量低于当前 20% 时全沉积并停止。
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
    //   容量 64：角扫描候选 = 精确命中集合（典型 6~20），正常不会触顶；超限时截断后续候选。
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

    int nOut = 0;   // 已写入 outEvents 的条数

    // ── 热射线：第一片非毁甲沉积后停止（保持原行为）──
    if (ray.thermal) {
        const auto& h = hitBuf[0];
        auto& plate = armor.GetPlates()[h.idx];
        float E_deposit = ray.energy0;
        const float hitDist = h.t * ray.maxDist;
        if (ray.propK > 0.f && hitDist > 1e-3f)
            E_deposit *= (ray.propK / hitDist);

        armor.AccumulateDamage(h.idx, E_deposit, ray.dir);

        if (outEvents && E_deposit > 1.f && nOut < kMaxRayHits) {
            sf::Vector2f localCenter = (plate.localA + plate.localB) * 0.5f;
            outEvents[nOut++] = {armor.LocalToWorld(localCenter), E_deposit, plate.length};
        }
        if (plate.IsDestroyed() && plate.moduleId >= 0)
            armor.DestroyModule(plate.moduleId);
        return nOut;
    }

    // ── 核爆射线：逐片透射 ──
    //   E_hit 用「源能量 × 1/r × 已穿片透射率乘积」计算，
    //   不能对剩余能量重复乘 1/r（否则每穿一片就多衰减一次）。
    const float E0 = ray.energy0;
    float trans = 1.f;
    bool  first = true;

    for (int k = 0; k < nHits; ++k) {
        const auto& h = hitBuf[k];
        auto& plate = armor.GetPlates()[h.idx];
        if (plate.IsDestroyed()) continue;

        const float hitDist = h.t * ray.maxDist;
        const float E_hit = (ray.propK > 0.f && hitDist > 1e-3f)
            ? E0 * (ray.propK / hitDist) * trans
            : E0 * trans;
        if (!(E_hit > 0.f)) break;

        // 反射舰：100% 辐射免疫；只吃首次冲量，不沉积、不穿透。
        if (armor.IsReflective()) {
            armor.DepositNuke(h.idx, 0.f, 0.f,
                              first ? ray.impulse0 : 0.f,
                              ray.dir, armor.LocalToWorld(h.lp));
            break;
        }

        const float rho = plate.material ? plate.material->density : 0.f;
        const float T   = ArmorSystem::NukeTransmission(plate.maxThickness_m, rho);
        const float T_use = (T < ArmorSystem::kNukePenetrationStopT) ? 0.f : T;
        const float E_dep = E_hit * (1.f - T_use);

        armor.DepositNuke(h.idx, E_dep, E_hit,
                          first ? ray.impulse0 : 0.f,
                          ray.dir, armor.LocalToWorld(h.lp));

        if (outEvents && E_dep > 1.f && nOut < kMaxRayHits) {
            sf::Vector2f localCenter = (plate.localA + plate.localB) * 0.5f;
            outEvents[nOut++] = {armor.LocalToWorld(localCenter), E_dep, plate.length};
        }

        first = false;
        if (T_use <= 0.f) break;   // 透射 < 20% → 全沉积，停止
        trans *= T_use;
    }
    return nOut;
}


// 传播衰减系数：命中距离 r 处能量 = 携带能量 × kPropK / r。0.5 → 1/(2r)。
//   与扇区分配（E×Δθ/2π，Δθ 带一个 1/r）合起来 = 全向 1/r² 能流 E/(4πr²)（推导见 .h）。
constexpr float kPropK = 0.5f;

void ProcessNuke(sf::Vector2f origin, float yield_J,
                 float warheadMass_kg, float eta_kinetic,
                 const std::vector<ArmorSystem*>& targets) {
    // ★ 等离子冲量：按射线扇区分配，随 ApplyRay → DepositNuke 累计，
    //   最终由 ArmorSystem::FlushNukeImpulse 施加。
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
            ApplyRay(*armor, r, cand, nCand, nullptr);
        }

        armor->FlushFrameImpulse();
    }
}

} // namespace NukeDamage
