#include "AreaDamage.h"
#include "../system/armor/ArmorSystem.h"
#include "ArmorCollision.h"
#include "effects.h"
#include <cmath>
#include <algorithm>
#include <array>
#include <iostream>

namespace AreaDamage {

// ============================================================
// 内部: 单条射线处理
// 能量立即结算 (穿透), 冲量延迟到帧末统一结算
// ============================================================

static void ApplyRay(ArmorSystem& armor, const Ray& ray,
                     sf::Vector2f enemyVel,
                     ParticleSystem* particles,
                     DamageType type) {
    sf::Vector2f lp  = armor.WorldToLocal(ray.origin);
    sf::Vector2f lp2 = armor.WorldToLocal(ray.origin + ray.dir * ray.maxDist);
    sf::Vector2f lv  = lp2 - lp;

    struct Hit { float t; int idx; };
    // ★ 栈上定长缓冲：避免每条射线堆分配 + sort（热路径，尾焰每帧可达数百射线）
    std::array<Hit, 32> hitBuf;
    int nHits = 0;
    const auto& plates = armor.GetPlates();
    for (int i = 0; i < static_cast<int>(plates.size()); ++i) {
        if (plates[i].IsDestroyed()) continue;
        auto hr = LineSegmentIntersect(lp, lv, plates[i].localA, plates[i].localB);
        if (hr.hit && hr.time > 1e-6f && nHits < 32)
            hitBuf[nHits++] = {hr.time, i};
    }
    if (nHits == 0) return;

    std::sort(hitBuf.begin(), hitBuf.begin() + nHits,
        [](const Hit& a, const Hit& b) { return a.t < b.t; });

    float E_remain = ray.energy0;  // 剩余能量 (J)
    float I_remain = ray.impulse0; // 剩余冲量 (N·s)

    for (int k = 0; k < nHits; ++k) {
        const auto& h = hitBuf[k];
        auto& plate = armor.GetPlates()[h.idx];
        if (plate.IsDestroyed()) continue;

        float energyBefore = plate.energy;

        // 按吸收比例分配冲量
        float impFrac = (ray.energy0 > 0.f) ? (E_remain / ray.energy0) : 0.f;
        float impToPlate = ray.impulse0 * impFrac;

        // 范围伤害: 能量立即, 冲量入池
        armor.AccumulateDamage(h.idx, E_remain, impToPlate, type);
        float absorbed = energyBefore - plate.energy;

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
            if (plate.moduleId >= 0) {
                armor.DestroyModule(plate.moduleId);
                auto* def = armor.GetModuleDef(plate.moduleId);
                if (def) std::cout << "[AREA] Module destroyed: "
                                   << def->name << std::endl;
            }
        } else {
            E_remain = 0.f;
            break;
        }

        if (E_remain <= 0.f) break;
    }
}

// ============================================================
// 内部: 自适应射线数
// ============================================================

static int ComputeRayCount(const ArmorSystem& armor, sf::Vector2f origin,
                           float fanWidth) {
    sf::FloatRect aabb = armor.GetAABB();
    sf::Vector2f c(aabb.position.x + aabb.size.x * 0.5f,
                   aabb.position.y + aabb.size.y * 0.5f);
    float dist = std::sqrt(
        (c.x - origin.x) * (c.x - origin.x) +
        (c.y - origin.y) * (c.y - origin.y));
    if (dist < 1.f) dist = 1.f;

    float shipLen = std::max(aabb.size.x, aabb.size.y);
    float plateCnt = static_cast<float>(armor.GetPlates().size());
    if (plateCnt < 1.f) plateCnt = 1.f;
    float plateW = shipLen / plateCnt;
    float raySpacing = plateW * 0.25f;

    float angularSpan = 2.f * std::atan2(fanWidth * 0.5f, dist);
    float angleStep = raySpacing / dist;
    if (angleStep < 0.001f) angleStep = 0.001f;

    int count = static_cast<int>(std::ceil(angularSpan / angleStep));
    if (count < 8) count = 8;
    if (count > 720) count = 720;
    return count;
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
        int nRays = ComputeRayCount(*armor, origin, fanW);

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
            ApplyRay(*armor, r, {0.f, 0.f}, nullptr, DT_Nuke);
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
        int nRays = ComputeRayCount(*armor, origin, fanW);
        if (nRays < 8) nRays = 8;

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

        for (int i = 0; i < nRays; ++i) {
            float a = baseAngle - halfRadH + angularStep * static_cast<float>(i);
            float alpha = std::abs(a - baseAngle);  // 偏离中心线的角度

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
            ApplyRay(*armor, r, enemyVel, particles, DT_Exhaust);
        }

        // 帧末统一结算冲量
        armor->FlushFrameImpulse();
    }
}

} // namespace AreaDamage
