#pragma once
#include "Warhead.h"

// ============================================================
// NuclearWarhead — 核战斗部
// ============================================================
class NuclearWarhead : public Warhead {
public:
    NuclearWarhead(float yield_J, float mass_kg,
                   float etaKinetic = 0.05f, float radius_m = 20000.f);

    warHeadExplosion detonate(const DetonationContext& ctx) const override;
    const char* getName() const override { return "Nuclear"; }

    float getYield()       const { return m_yield_J; }
    float getEtaKinetic()  const { return m_etaKinetic; }
    float getRadius()      const { return m_radius_m; }

private:
    float m_yield_J;
    float m_etaKinetic;
    float m_radius_m;
};
