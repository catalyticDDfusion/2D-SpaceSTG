#include "NuclearWarhead.h"
#include "core/Constants.h"                  // Const::PI
#include "../../armor/ArmorSystem.h"       // ArmorSystem (complete type)
#include "../../../entities/Missile.h"     // Missile
#include "../../armor/NukeDamage.h"       // NukeDamage::ProcessNuke (射线式面积杀伤)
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
    //   距离基准 = 质心（装甲位姿枢轴是船体原点，两者相差 Body::m_comLocal）。
    std::vector<ArmorSystem*> inRange;
    for (auto* armor : ctx.armorTargets) {
        if (!armor) continue;
        const sf::Vector2f c = armor->GetCenterOfMassWorld();
        const float dx = ctx.position.x - c.x;
        const float dy = ctx.position.y - c.y;
        const float dp = std::sqrt(dx * dx + dy * dy);
        if (dp < m_radius_m)
            inRange.push_back(armor);
    }
    if (!inRange.empty()) {
        NukeDamage::ProcessNuke(ctx.position, m_yield_J, mass_kg,
                                m_etaKinetic, inRange);
    }

    // ★ 导弹不在此单独结算：ArmorTargets::build 已把存活导弹的装甲并入
    //   armorTargets（见 SolidImpact.cpp），上面这轮射线扇区已覆盖它们。
}
