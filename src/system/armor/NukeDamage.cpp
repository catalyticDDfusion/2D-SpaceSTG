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

int ApplyRay(ArmorSystem& armor, const Ray& ray,
             const int* cand, int nCand,
             AbsorbEvent* outEvents) {
    sf::Vector2f lp  = armor.WorldToLocal(ray.origin);
    sf::Vector2f lp2 = armor.WorldToLocal(ray.origin + ray.dir * ray.maxDist);
    sf::Vector2f lv  = lp2 - lp;

    struct Hit { float t; int idx; sf::Vector2f lp; };
    std::array<Hit, kMaxRayHits> hitBuf;
    int nHits = 0;
    const auto& plates = armor.GetPlates();
    if (cand) {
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

    int nOut = 0;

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
constexpr float kPropK = 0.5f;

// 强制摧毁区：热辐射能流达到该阈值的位置，甲片不参与射线判定而直接整片摧毁。
constexpr float kForcedDestroyFluence_Jpm2 = 10.f * 1e9f;

namespace {

inline float lengthSq(sf::Vector2f v) {
    return v.x * v.x + v.y * v.y;
}

// 强制摧毁区先删甲，让本帧后续射线直接穿过这些孔洞命中内部结构。
// 这是有意的“核心透明化”语义，被删甲片不扣射线能量、也不产生该次爆炸的冲量。
void crumplePlatesInForcedCore(ArmorSystem& armor, sf::Vector2f worldOrigin,
                               float radius, float radius2) {
    const sf::FloatRect box = armor.GetAABB();
    const sf::Vector2f boxCenter(box.position.x + box.size.x * 0.5f,
                                 box.position.y + box.size.y * 0.5f);
    const float halfDiagonal = 0.5f * std::sqrt(lengthSq({box.size.x, box.size.y}));
    const float reach = radius + halfDiagonal;
    if (lengthSq(boxCenter - worldOrigin) > reach * reach) return;   // 粗筛：球与 AABB 的包围球不相交

    const sf::Vector2f lo = armor.WorldToLocal(worldOrigin);
    const auto& plates = armor.GetPlates();
    for (int i = 0; i < static_cast<int>(plates.size()); ++i) {
        if (plates[i].IsDestroyed()) continue;

        const sf::Vector2f dA = plates[i].localA - lo;
        if (lengthSq(dA) <= radius2) { armor.CrumplePlate(i); continue; }
        const sf::Vector2f dB = plates[i].localB - lo;
        if (lengthSq(dB) <= radius2) { armor.CrumplePlate(i); continue; }

        // 两端都在圆外：仅当最近点落在段内时才可能穿过圆。
        const sf::Vector2f e = plates[i].localB - plates[i].localA;
        const float len2 = lengthSq(e);
        if (!(len2 > 1e-12f)) continue;
        const float p = dA.x * e.x + dA.y * e.y;
        if (p >= 0.f || -p >= len2) continue;
        const float t = -p / len2;
        const sf::Vector2f closest{dA.x + e.x * t, dA.y + e.y * t};
        if (lengthSq(closest) <= radius2) armor.CrumplePlate(i);
    }
}

} // namespace

void ProcessNuke(sf::Vector2f origin, float yield_J,
                 float warheadMass_kg, float eta_kinetic,
                 const std::vector<ArmorSystem*>& targets) {
    // I_plasma_total = warheadMass × v_debris，v_debris = √(2·yield·eta/warheadMass)
    // ∴ I_plasma_total = √(2 × yield × eta_kinetic × warheadMass)
    float I_plasma_total = std::sqrt(2.f * yield_J * eta_kinetic * warheadMass_kg);

    // 热辐射总能量（动能份额 η 走等离子冲量，不在射线里）
    float E_thermal = yield_J * (1.f - eta_kinetic);
    const float forcedR2 = (E_thermal > 0.f && std::isfinite(E_thermal))
        ? E_thermal / (4.f * Const::PI * kForcedDestroyFluence_Jpm2) : 0.f;
    const float forcedR = std::sqrt(forcedR2);

    for (auto* armor : targets) {
        if (!armor) continue;

        // 反射舰 100% 辐射免疫，不进入强制摧毁区；其射线冲量仍按原路径处理。
        if (forcedR2 > 0.f && !armor->IsReflective())
            crumplePlatesInForcedCore(*armor, origin, forcedR, forcedR2);

        // 扇区：瞄质心、盖整船、密度由甲片标准长度定（见 ArmorSystem::ComputeRayFan）
        ArmorSystem::RayFan fan = armor->ComputeRayFan(origin);
        if (fan.nRays <= 0) continue;

        // ★ 每条射线携带【它所占角度扇区的能量】：E × Δθ/2π —— 打空 = 那个
        //   方向真的没接到辐射，本该丢（不能先按立体角截获再把结果摊到整圈）。
        const float sectorFrac = fan.step / Const::TWO_PI;
        const float E_per_ray  = E_thermal      * sectorFrac;
        const float I_per_ray  = I_plasma_total * sectorFrac;

        // ── 候选集：角扫描线（与尾焰同款，见 AngleSweep.h）──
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
