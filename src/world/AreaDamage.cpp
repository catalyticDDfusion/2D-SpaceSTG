#include "AreaDamage.h"
#include "../system/armor/ArmorSystem.h"
#include "ArmorCollision.h"
#include "effects.h"
#include <cmath>
#include <algorithm>
#include <array>

namespace AreaDamage {

// ============================================================
// 内部: 角区间扫描线的复用缓冲（单线程；每帧每目标复用，热路径零分配）
// ============================================================
namespace {
constexpr float kPi     = 3.14159265f;
constexpr float kTwoPi  = 6.28318531f;
// 角区间外扩容差：抵消 atan2 / 局部变换往返的浮点误差，并兜住"射线正好掠过甲片端点"
constexpr float kAngEps = 1e-4f;

struct SweepEvent {
    float angle;   // 相对扇区中心线的角度
    int   idx;     // 甲片索引
    bool  add;     // true = 进入活跃集, false = 离开
};

struct AngleSweep {
    std::vector<SweepEvent> events;   // 每目标重建
    std::vector<int>        active;   // 当前角度上的活跃甲片（含恒参与兜底项）
};

AngleSweep& angleSweep() {
    static AngleSweep s;
    return s;
}
} // namespace

// ============================================================
// 内部: 单条射线处理
// 能量立即结算 (穿透), 冲量延迟到帧末统一结算
// ============================================================

static void ApplyRay(ArmorSystem& armor, const Ray& ray,
                     sf::Vector2f enemyVel,
                     ParticleSystem* particles,
                     const int* cand = nullptr, int nCand = 0) {
    sf::Vector2f lp  = armor.WorldToLocal(ray.origin);
    sf::Vector2f lp2 = armor.WorldToLocal(ray.origin + ray.dir * ray.maxDist);
    sf::Vector2f lv  = lp2 - lp;

    struct Hit { float t; int idx; };
    // ★ 栈上定长缓冲：避免每条射线堆分配 + sort（热路径，尾焰每帧可达上千射线）。
    //   容量 64：角扫描下候选 = 精确命中集合（典型 6~20），留余量避免截断
    //   （截断会丢掉最近甲片，结果变得不确定）。cand==nullptr 时走全扫描。
    std::array<Hit, 64> hitBuf;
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
                hitBuf[nHits++] = {hr.time, i};
        }
    } else {
        for (int i = 0; i < static_cast<int>(plates.size()); ++i) {
            if (plates[i].IsDestroyed()) continue;
            auto hr = LineSegmentIntersect(lp, lv, plates[i].localA, plates[i].localB);
            if (hr.hit && hr.time > 1e-6f && nHits < static_cast<int>(hitBuf.size()))
                hitBuf[nHits++] = {hr.time, i};
        }
    }
    if (nHits == 0) return;

    std::sort(hitBuf.begin(), hitBuf.begin() + nHits,
        [](const Hit& a, const Hit& b) { return a.t < b.t; });

    float E_remain = ray.energy0;  // 剩余能量 (J)

    for (int k = 0; k < nHits; ++k) {
        const auto& h = hitBuf[k];
        auto& plate = armor.GetPlates()[h.idx];
        if (plate.IsDestroyed()) continue;

        // 热辐射均匀剥蚀甲块
        armor.AccumulateDamage(h.idx, E_remain);
        float absorbed = E_remain;  // 全部能量被甲片吸收

        // 粒子: 随机生成 (期望值 = absorbed × 1e-5, 避免截断)
        if (absorbed > 1.f && particles && plate.length > 0.f) {
            float pExpect = absorbed * 1e-5f;
            int nP = static_cast<int>(pExpect);
            float frac = pExpect - static_cast<float>(nP);
            if (frac > 0.f && static_cast<float>(rand()) / static_cast<float>(RAND_MAX) < frac)
                nP += 1;
            if (nP > 30) nP = 30;

            if (nP > 0) {
                sf::Vector2f localCenter = (plate.localA + plate.localB) * 0.5f;
                sf::Vector2f worldCenter = armor.LocalToWorld(localCenter);
                // 粒子方向: 顺尾焰流飞走 (远离喷口)
                sf::Vector2f flowDir = worldCenter - ray.origin;
                float len2 = flowDir.x * flowDir.x + flowDir.y * flowDir.y;
                if (len2 > 0.0001f) flowDir /= std::sqrt(len2);
                particles->emit(
                    worldCenter,
                    enemyVel,
                    flowDir,
                    20.f,
                    6000.f, 3000.f,
                    nP,
                    0.15f, 0.05f,
                    sf::Color(255, 240, 180)
                );
            }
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
}


// ============================================================
// 公开: 核弹
// ============================================================

void ProcessNuke(sf::Vector2f origin, float yield_J,
                 float warheadMass_kg, float eta_kinetic,
                 const std::vector<ArmorSystem*>& targets) {
    // I_plasma_total = warheadMass × v_debris
    // v_debris = √(2 × yield × eta_kinetic / warheadMass)
    // ∴ I_plasma_total = √(2 × yield × eta_kinetic × warheadMass)
    float I_plasma_total = std::sqrt(2.f * yield_J * eta_kinetic * warheadMass_kg);

    for (auto* armor : targets) {
        if (!armor) continue;

        sf::FloatRect aabb = armor->GetAABB();
        sf::Vector2f c(aabb.position.x + aabb.size.x * 0.5f,
                       aabb.position.y + aabb.size.y * 0.5f);
        float dist = std::sqrt(
            (c.x - origin.x) * (c.x - origin.x) +
            (c.y - origin.y) * (c.y - origin.y));
        float shipLen = std::max(aabb.size.x, aabb.size.y);
        float fanW = shipLen * 1.5f;
        int nRays = armor->ComputeOptimalRayCount(origin, fanW);

        // 目标截获的能量/冲量 (各向同性, 热能和冲量同一衰减)
        float targetAngSpan = 2.f * std::atan2(fanW * 0.5f, dist);
        float solidAngFrac = targetAngSpan / (4.f * 3.14159265f);
        float E_to_target = yield_J * solidAngFrac;
        float I_to_target = I_plasma_total * solidAngFrac;

        float step = 2.f * 3.14159265f / static_cast<float>(nRays);
        float maxD = dist + fanW;

        // 每射线: X射线热能 + 等离子冲量
        float E_per_ray = E_to_target * (1.f - eta_kinetic) / static_cast<float>(nRays);
        float I_per_ray = I_to_target / static_cast<float>(nRays);

        for (int i = 0; i < nRays; ++i) {
            float a = step * static_cast<float>(i);
            sf::Vector2f d(std::cos(a), std::sin(a));
            Ray r{origin, d, maxD, E_per_ray, I_per_ray};
            ApplyRay(*armor, r, {0.f, 0.f}, nullptr);
        }

        // 帧末统一结算冲量
        armor->FlushFrameImpulse();
    }
}

// ============================================================
// 公开: 尾焰
// ============================================================

void ProcessExhaust(sf::Vector2f origin, sf::Vector2f thrustDir,
                    float halfRadO, float halfRadH,
                    float power_W, float dt,
                    const std::vector<ArmorSystem*>& targets,
                    const std::vector<sf::Vector2f>& targetVelocities,
                    ParticleSystem* particles) {
    // ★ 无功率 / 无锥角 ⇒ 无尾焰伤害。防 0×∞=NaN 污染剥蚀
    //   （引擎关闭或尾焰未活跃时 tan=0；此处显式兜底，不依赖调用方）
    if (!(power_W > 0.f) || !std::isfinite(power_W) ||
        !(halfRadO > 0.f) || !(halfRadH > 0.f))
        return;

    float E_total = power_W * dt;
    float baseAngle = std::atan2(thrustDir.y, thrustDir.x);
    float checkRad = halfRadH * 1.5f;               // 锥角预筛容差
    float diffRad  = halfRadH - halfRadO;            // 衰减区宽度
    float invDiff2 = (diffRad > 0.001f) ? 1.f / (diffRad * diffRad) : 1e6f;

    for (size_t ti = 0; ti < targets.size(); ++ti) {
        ArmorSystem* armor = targets[ti];
        if (!armor) continue;

        sf::FloatRect aabb = armor->GetAABB();
        sf::Vector2f c(aabb.position.x + aabb.size.x * 0.5f,
                       aabb.position.y + aabb.size.y * 0.5f);
        sf::Vector2f toTarget = c - origin;
        float dist2 = toTarget.x * toTarget.x + toTarget.y * toTarget.y;
        float dist  = std::sqrt(dist2);
        if (dist < 1.f) dist = 1.f;

        // ---- 锥角预筛 ----
        float cosToTarget = (toTarget.x * thrustDir.x + toTarget.y * thrustDir.y) / dist;
        float angleToTarget = std::acos(std::clamp(cosToTarget, -1.f, 1.f));
        float targetHalfAng = std::atan2(std::max(aabb.size.x, aabb.size.y) * 0.75f, dist);
        if (angleToTarget - targetHalfAng > checkRad) continue;

        float coneW = 2.f * dist * halfRadH;  // 小角度: tanθ≈θ
        float shipLen = std::max(aabb.size.x, aabb.size.y);
        float fanW = std::max(coneW, shipLen * 1.5f);
        int nRays = armor->ComputeOptimalRayCount(origin, fanW);

        // ---- 能量分配 (锥宽 = 2×halfRadH) ----
        float targetAngSpan = 2.f * std::atan2(fanW * 0.5f, dist);
        float coneFrac = targetAngSpan / (2.f * halfRadH);
        if (coneFrac > 1.f) coneFrac = 1.f;
        float E_to_target = E_total * coneFrac;

        // 射线跨度: ±halfRadH; z轴衰减: halfRadO
        float angularStep = 2.f * halfRadH / static_cast<float>(nRays);
        float maxD = dist + fanW;
        float invDistAtten = 1.f / (halfRadO * dist);   // 1/(tanθ_O·R)

        sf::Vector2f enemyVel = (ti < targetVelocities.size())
            ? targetVelocities[ti] : sf::Vector2f(0.f, 0.f);

        // ══ 角区间扫描线：把「每射线 × 全部甲片」换成「每射线 × 活跃甲片」══
        //   线段相对原点张开的角区间 [∠A,∠B] 精确等于"能命中它的射线方向集合"
        //   （凸集性质：线段不在原点背后时，射线命中 ⟺ 方向落在该区间内）。
        //   于是把 2P 个端点事件按角排序、随射线角递增扫描，任意时刻的活跃集
        //   就是该角度所有可能被命中的甲片（典型 6~20 片，而非 P≈175 片）。
        //   ★ 射线密度、能量分配、衰减权重全部不变；候选仍交给
        //     LineSegmentIntersect 判定，所以平行拒绝 / u∈[0,1] / t>1e-6 逐字保留。
        auto& sw = angleSweep();
        sw.events.clear();
        sw.active.clear();
        {
            const sf::Vector2f lp    = armor->WorldToLocal(origin);
            const sf::Vector2f ldir  = armor->WorldToLocal(origin + thrustDir) - lp;
            const float        lbase = std::atan2(ldir.y, ldir.x);   // 刚体变换保角
            const auto& plates = armor->GetPlates();
            for (int i = 0; i < static_cast<int>(plates.size()); ++i) {
                if (plates[i].IsDestroyed()) continue;   // 与旧行为一致：已毁甲片不参与
                const sf::Vector2f dA = plates[i].localA - lp;
                const sf::Vector2f dB = plates[i].localB - lp;
                float tA = std::remainder(std::atan2(dA.y, dA.x) - lbase, kTwoPi);
                float tB = std::remainder(std::atan2(dB.y, dB.x) - lbase, kTwoPi);
                float lo = std::min(tA, tB), hi = std::max(tA, tB);
                if (hi - lo > kPi) {
                    // 角区间跨过背面（原点极近甲片或在线上）→ 区间不可靠，
                    // 该甲片恒参与本目标所有射线（兜底，宁多测不漏）
                    sw.active.push_back(i);
                    continue;
                }
                if (hi < -halfRadH || lo > halfRadH) continue;   // 完全在扇区外 → 永不命中
                sw.events.push_back({std::max(lo, -halfRadH) - kAngEps, i, true});
                sw.events.push_back({std::min(hi,  halfRadH) + kAngEps, i, false});
            }
            std::sort(sw.events.begin(), sw.events.end(),
                [](const SweepEvent& x, const SweepEvent& y) { return x.angle < y.angle; });
        }
        size_t evCursor = 0;

        for (int i = 0; i < nRays; ++i) {
            float a = baseAngle - halfRadH + angularStep * static_cast<float>(i);
            float alpha = std::abs(a - baseAngle);  // 偏离中心线的角度
            const float rel = a - baseAngle;        // 与射线方向同一算式，边界判定完全一致

            // 推进扫描线到本射线角度：进入/离开活跃集
            while (evCursor < sw.events.size() && sw.events[evCursor].angle <= rel) {
                const SweepEvent& e = sw.events[evCursor++];
                if (e.add) {
                    sw.active.push_back(e.idx);
                } else {
                    for (size_t k = 0; k < sw.active.size(); ++k) {
                        if (sw.active[k] == e.idx) {
                            sw.active[k] = sw.active.back();
                            sw.active.pop_back();
                            break;
                        }
                    }
                }
            }
            if (sw.active.empty()) continue;   // 该角度无任何可命中甲片（能量无归属，与旧行为一致）

            // 权重: 氧内=1.0, 氢区=二次反比衰减至~0.01
            float w;
            if (alpha <= halfRadO) {
                w = 1.0f;
            } else {
                float dAlpha = alpha - halfRadO;
                w = 1.0f / (1.0f + 100.f * dAlpha * dAlpha * invDiff2);
            }

            float E_ray = E_to_target * w / static_cast<float>(nRays) * invDistAtten;

            sf::Vector2f d(std::cos(a), std::sin(a));
            Ray r{origin, d, maxD, E_ray, 0.f};  // 尾焰纯热辐射, 冲量为0
            ApplyRay(*armor, r, enemyVel, particles,
                     sw.active.data(), static_cast<int>(sw.active.size()));
        }

        // 帧末统一结算冲量
        armor->FlushFrameImpulse();
    }
}

} // namespace AreaDamage
