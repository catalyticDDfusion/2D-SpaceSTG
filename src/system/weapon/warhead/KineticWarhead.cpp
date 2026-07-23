#include "KineticWarhead.h"
#include "../../../entities/Missile.h"  // warHeadExplosion

// 动能战斗部不爆炸 — 返回微小视觉标记（闪烁点）
warHeadExplosion KineticWarhead::detonate(const DetonationContext& ctx) const {
    return warHeadExplosion(ctx.position, sf::Vector2f(0.f, 0.f), 5.f, 0.f);
}

// 动能撞击：½mv² + mv
DamagePacket KineticWarhead::onKineticImpact(float residualMass_kg,
                                               float impactVelocity_mps) const {
    float ke = 0.5f * residualMass_kg * impactVelocity_mps * impactVelocity_mps;
    float impulse = residualMass_kg * impactVelocity_mps;
    return DamagePacket::Kinetic(ke, impulse);
}
