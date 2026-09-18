#include "AreaDamage.h"
#include "core/Constants.h"                  // Const::PI / Const::TWO_PI
#include "../system/armor/ArmorSystem.h"
#include "../system/armor/NukeDamage.h"      // ApplyRay / Ray / AbsorbEvent
#include "effects.h"                         // ParticleSystem
#include <cmath>
#include <cstdlib>                           // rand / RAND_MAX (烧蚀粒子数量抖动)
#include <algorithm>

namespace AreaDamage {

// ============================================================
// 内部: 角区间扫描线的复用缓冲（单线程；每帧每目标复用，热路径零分配）
// ============================================================
namespace {
// 角区间外扩容差：抵消 atan2 / 局部变换往返的浮点误差，并兜住"射线正好掠过甲片端点"
constexpr float kAngEps = 1e-4f;

// ---- V2 尾焰规格：唯一的调参处 ----
// 采样余量 = 【船半张角】的倍数。必须 kCullHalfScale >= kRayHalfScale，
// 否则会筛掉"射线窗口本可命中"的目标 ⇒ 结果与采样口径耦合。
constexpr float kCullHalfScale = 2.5f;   // 粗筛：便宜，留大余量兜住 AABB 中心偏船心
constexpr float kRayHalfScale  = 1.5f;   // 射线窗口：贵，贴紧船（1.5 = 覆盖整个 AABB 的最小值）

// 沿程因子的单位长度 D(m) = 甲片模型虚拟宽度 1 m
//   （AccumulateDamage: energyPerMeter = eFail*rho*length*1e6 ⇒ 甲片 = 长 × 1m × 厚）
//   ⇒ 沿程 = 1/(r*theta_H + 1) ≡ D/(r*theta_H + D)
constexpr float kAlongDepth_m = 1.f;

// 角向形状 w(theta) = (pi/2)cos(pi*theta/(2*theta_H))；theta 相对【尾焰轴】，锥内均值 1、边缘 0
//   ★ 必须配占比 dtheta/(2*theta_H)：两者相乘后全锥求和 = E_total
inline float exhaustShape(float theta, float halfThetaH) {
    return (Const::PI * 0.5f) * std::cos(Const::PI * theta / (2.f * halfThetaH));
}

struct SweepEvent {
    float angle;   // 相对【尾焰轴】的角度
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

// ============================================================
// 烧蚀粒子：AbsorbEvent（哪片甲吸收了多少）→ ParticleSystem::emit
// ============================================================
// ★ 这段以前长在 NukeDamage::ApplyRay 里，把 ParticleSystem 一路拖进 sim 层。
//   现在 sim 只报告"哪片甲吸收了 absorbed_J"，这里负责把它变成画面。
//   数量抖动保留原算式（期望值 nP = E×1e-5，小数部分按概率补 1，上限 30）。
void emitAblationParticles(ParticleSystem& ps, const NukeDamage::AbsorbEvent* evs,
                           int nEv, sf::Vector2f rayOrigin, sf::Vector2f enemyVel) {
    for (int e = 0; e < nEv; ++e) {
        const NukeDamage::AbsorbEvent& ev = evs[e];
        if (ev.plateLength_m <= 0.f) continue;   // 退化甲片：原逻辑即不发粒子

        float pExpect = ev.absorbed_J * 1e-5f;
        int nP = static_cast<int>(pExpect);
        float frac = pExpect - static_cast<float>(nP);
        if (frac > 0.f && static_cast<float>(rand()) / static_cast<float>(RAND_MAX) < frac)
            nP += 1;
        if (nP > 30) nP = 30;
        if (nP <= 0) continue;

        // 粒子方向: 顺尾焰流飞走 (远离喷口)
        sf::Vector2f flowDir = ev.worldCenter - rayOrigin;
        float len2 = flowDir.x * flowDir.x + flowDir.y * flowDir.y;
        if (len2 > 0.0001f) flowDir /= std::sqrt(len2);

        ps.emit(ev.worldCenter, enemyVel, flowDir,
                20.f, 6000.f, 3000.f,
                nP, 0.15f, 0.05f,
                sf::Color(255, 240, 180));
    }
}
} // namespace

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
        !(halfRadH > 0.f) || !std::isfinite(halfRadH))
        return;
    (void)halfRadO;   // V2: 伤害只用【氢】层半角；氧层(theta_O)只服务遮挡/渲染，不再参与伤害

    const float E_total   = power_W * dt;
    const float baseAngle = std::atan2(thrustDir.y, thrustDir.x);
    const float axisX = thrustDir.x;   // 尾焰轴（ShipEntity::computeNozzleAnchor 已单位化）
    const float axisY = thrustDir.y;

    for (size_t ti = 0; ti < targets.size(); ++ti) {
        ArmorSystem* armor = targets[ti];
        if (!armor) continue;

        const sf::FloatRect aabb = armor->GetAABB();
        const sf::Vector2f c(aabb.position.x + aabb.size.x * 0.5f,
                             aabb.position.y + aabb.size.y * 0.5f);
        const sf::Vector2f toTarget = c - origin;
        float dist = std::sqrt(toTarget.x * toTarget.x + toTarget.y * toTarget.y);
        if (dist < 1.f) dist = 1.f;

        const float shipLen     = std::max(aabb.size.x, aabb.size.y);
        const float shipHalfAng = 0.5f * shipLen / dist;   // 船相对原点的半张角（小角近似）

        // 目标中心方向相对尾焰轴的有符号角（窗口以船心为中心）
        const float dotAT = toTarget.x * axisX + toTarget.y * axisY;
        const float crsAT = axisX * toTarget.y - axisY * toTarget.x;
        const float signedTarget = std::atan2(crsAT, dotAT);

        // 粗筛：|中心角| <= theta_H + 2.5×船半张角，否则整船在锥外
        const float cullHalf = kCullHalfScale * shipHalfAng;
        if (signedTarget - cullHalf > halfRadH || signedTarget + cullHalf < -halfRadH)
            continue;

        // 射线窗口 = [船心 ± 1.5×船半张角] ∩ [轴 ± theta_H]：锥外的船体照不到、船外的锥体不发线
        const float rayHalf = kRayHalfScale * shipHalfAng;
        const float wLo = std::max(signedTarget - rayHalf, -halfRadH);
        const float wHi = std::min(signedTarget + rayHalf,  halfRadH);
        if (!(wHi > wLo)) continue;                 // 交集为空 ⇒ 未被照射，零伤害

        // 射线密度：按窗口弧宽走现有自适应口径（甲片标准长/4）
        const float windowSpan = wHi - wLo;
        const int   nRays  = armor->ComputeOptimalRayCount(origin, windowSpan * dist);
        const float dTheta = windowSpan / static_cast<float>(nRays);
        const float shareK = dTheta / (2.f * halfRadH);                  // 单射线占比 dθ/(2θ_H)
        const float alongK = 1.f / (dist * halfRadH + kAlongDepth_m);     // 沿程 D/(r·θ_H+D)
        const float maxD   = dist + shipLen;                             // 覆盖整个 AABB

        sf::Vector2f enemyVel = (ti < targetVelocities.size())
            ? targetVelocities[ti] : sf::Vector2f(0.f, 0.f);

        // ══ 角区间扫描线：把「每射线 × 全部甲片」换成「每射线 × 活跃甲片」══
        //   线段相对原点张开的角区间 = "能命中它的射线方向集合"（凸集性质）⇒ 沿角扫描
        //   即得任意角度的候选集（典型 6~20 片，而非 P≈175 片）。
        //   ★ 只决定候选集；命中判定仍由 LineSegmentIntersect 给出（平行 / u∈[0,1] / t>1e-6 保留）。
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
                float tA = std::remainder(std::atan2(dA.y, dA.x) - lbase, Const::TWO_PI);
                float tB = std::remainder(std::atan2(dB.y, dB.x) - lbase, Const::TWO_PI);
                float lo = std::min(tA, tB), hi = std::max(tA, tB);
                if (hi - lo > Const::PI) {
                    // 角区间跨过背面（原点极近甲片或在线上）→ 区间不可靠，
                    // 该甲片恒参与本目标所有射线（兜底，宁多测不漏）
                    sw.active.push_back(i);
                    continue;
                }
                if (hi < wLo || lo > wHi) continue;              // 完全在窗口外 → 永不命中
                sw.events.push_back({std::max(lo, wLo) - kAngEps, i, true});
                sw.events.push_back({std::min(hi, wHi) + kAngEps, i, false});
            }
            std::sort(sw.events.begin(), sw.events.end(),
                [](const SweepEvent& x, const SweepEvent& y) { return x.angle < y.angle; });
        }
        size_t evCursor = 0;

        // ★ 吸收事件缓冲必须在射线循环【外】：AbsorbEvent 有非平凡默认构造，
        //   放进循环会让编译器每条射线都刷一遍这 64 项。
        NukeDamage::AbsorbEvent evs[NukeDamage::kMaxRayHits];

        for (int i = 0; i < nRays; ++i) {
            // 中点采样；rel = 该射线相对【尾焰轴】的夹角（与扫描线同一口径）
            const float rel = wLo + dTheta * (static_cast<float>(i) + 0.5f);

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

            // 单射线能量 = 总能 × 角向形状 × 单射线占比 × 沿程
            const float E_ray = E_total * exhaustShape(rel, halfRadH) * shareK * alongK;

            const float a = baseAngle + rel;
            sf::Vector2f d(std::cos(a), std::sin(a));
            NukeDamage::Ray r{origin, d, maxD, E_ray, 0.f};  // 尾焰纯热辐射, 冲量为0

            // sim 算伤害并回报吸收事件 → 这里把它变成烧蚀粒子
            int nEv = NukeDamage::ApplyRay(
                *armor, r, sw.active.data(), static_cast<int>(sw.active.size()),
                particles ? evs : nullptr);
            if (particles && nEv > 0)
                emitAblationParticles(*particles, evs, nEv, origin, enemyVel);
        }

        // 甲片损伤结算：模块失能判定（幂等）
        armor->FlushFrameImpulse();
    }
}

} // namespace AreaDamage
