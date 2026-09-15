#include "NuclearWarhead.h"
#include "core/Constants.h"                  // Const::PI
#include "../../armor/ArmorSystem.h"       // ArmorSystem (complete type)
#include "../../../entities/Missile.h"     // Missile
#include "../../../world/AreaDamage.h"   // AreaDamage::ProcessNuke
#include "../../../world/ScreenFlash.h" // ScreenFlash (核爆白屏)
#include "../../../world/music.h"        // SoundEffectPlayer (核弹音效内置)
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

void NuclearWarhead::detonate(const DetonationContext& ctx) const {
    // 视听效果内置到战斗部：核弹音效
    SoundEffectPlayer::getInstance().play("nuke", 600.f, 1.f);

    // ★ 核爆白屏（全屏致盲）：这里是全项目唯一的核爆入口，所以触发点放这。
    //   峰值按【引爆瞬间】到玩家（观察点）的距离一次反比，0.5 s 内散尽。
    ScreenFlash::getInstance().trigger(ctx.position);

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
        float aRad = armor.GetRotation() * Const::PI / 180.f;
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
            float flux = m_yield_J * 0.5f / (4.f * Const::PI * d2);
            float energy = flux * projArea;

            // 热辐射均匀剥蚀甲块
            armor.AccumulateDamage(static_cast<int>(pi), energy);
        }

        armor.FlushFrameImpulse();
    }
}
