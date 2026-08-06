#include "NuclearWarhead.h"
#include "../../armor/ArmorSystem.h"       // ArmorSystem (complete type)
#include "../../../entities/Missile.h"     // warHeadExplosion, Missile
#include "../../../world/AreaDamage.h"   // AreaDamage::ProcessNuke
#include <cmath>
#include <algorithm>

NuclearWarhead::NuclearWarhead(float yield_J, float mass_kg,
                                float etaKinetic, float radius_m)
    : m_yield_J(yield_J)
    , m_etaKinetic(etaKinetic)
    , m_radius_m(radius_m)
{
    this->mass_kg = mass_kg;  // 基类字段：既是物理质量也是等离子体质量
}

warHeadExplosion NuclearWarhead::detonate(const DetonationContext& ctx) const {
    const float df = 150.f;
    warHeadExplosion expl(ctx.position, ctx.velocity * 0.1f, m_radius_m, df);

    // --- 收集范围内所有装甲 (平等遍历) ---
    std::vector<ArmorSystem*> inRange;
    for (auto* armor : ctx.armorTargets) {
        if (!armor) continue;
        float dx = ctx.position.x - armor->GetPosition().x;
        float dy = ctx.position.y - armor->GetPosition().y;
        float dp = std::sqrt(dx * dx + dy * dy);
        if (dp < m_radius_m)
            inRange.push_back(armor);
    }
    if (!inRange.empty()) {
        AreaDamage::ProcessNuke(ctx.position, m_yield_J, mass_kg,
                                m_etaKinetic, inRange);
    }

    // --- 链式反应：每甲片投影面积 × 平方反比 ---
    for (auto& other : ctx.missiles) {
        if (other.isDead()) continue;

        auto& armor = other.getArmor();
        float aRad = armor.GetRotation() * 3.14159265f / 180.f;
        float aCos = std::cos(aRad), aSin = std::sin(aRad);

        auto& plates = armor.GetPlates();
        for (size_t pi = 0; pi < plates.size(); ++pi) {
            auto& plate = plates[pi];
            if (plate.IsDestroyed()) continue;

            sf::Vector2f lc = (plate.localA + plate.localB) * 0.5f;
            sf::Vector2f wc = armor.LocalToWorld(lc);

            float dx = wc.x - ctx.position.x;
            float dy = wc.y - ctx.position.y;
            float d2 = dx * dx + dy * dy;
            if (d2 < 1.f) d2 = 1.f;
            float dist = std::sqrt(d2);
            if (dist >= m_radius_m) continue;

            sf::Vector2f dn(dx / dist, dy / dist);

            // 甲片法向量 (local → world)
            sf::Vector2f edge = plate.localB - plate.localA;
            sf::Vector2f ln(-edge.y, edge.x);
            float nl = std::sqrt(ln.x * ln.x + ln.y * ln.y);
            if (nl < 1e-9f) continue;
            ln /= nl;
            sf::Vector2f wn(ln.x * aCos - ln.y * aSin,
                            ln.x * aSin + ln.y * aCos);

            float facing = wn.x * dn.x + wn.y * dn.y;
            if (facing <= 0.f) continue;  // 背面

            float projArea = plate.length * facing;
            float flux = m_yield_J * 0.5f / (4.f * 3.14159265f * d2);
            float energy = flux * projArea;

            // ★ 走正式伤害管线（反射层跳过 / pendingImpulse 缓冲 / 模块死亡回调），
            //   不再直接 ApplyDamageToPlate
            armor.AccumulateDamage(static_cast<int>(pi), energy, 0.f, DT_Nuke);
        }

        // 帧末统一结算冲量（与 ProcessNuke/ProcessExhaust 一致）
        armor.FlushFrameImpulse();
    }

    return expl;
}
