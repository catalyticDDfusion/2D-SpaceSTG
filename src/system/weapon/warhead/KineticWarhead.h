#pragma once
#include "Warhead.h"

// ============================================================
// KineticWarhead — 动能战斗部（拦截器用）
// ============================================================
// 无爆炸效果。伤害全部来自动能撞击：剩余质量 × 相对速度。
// detonate() 返回极小视觉标记（几乎不可见）。
// onKineticImpact() 返回完整动能 DamagePacket。
// ============================================================

class KineticWarhead : public Warhead {
public:
    explicit KineticWarhead(float mass_kg = 5.f) {
        this->mass_kg = mass_kg;
    }

    // 动能战斗部不爆炸 — 返回微小视觉标记
    warHeadExplosion detonate(const DetonationContext& ctx) const override;

    // 动能撞击：½mv² 能量 + mv 冲量
    DamagePacket onKineticImpact(float residualMass_kg,
                                  float impactVelocity_mps) const override;

    const char* getName() const override { return "Kinetic"; }
};
