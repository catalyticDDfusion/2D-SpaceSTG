#pragma once
#include "Warhead.h"

// ============================================================
// NuclearWarhead — 核战斗部
// ============================================================
class NuclearWarhead : public Warhead {
public:
    // ★ 默认半径 20000m 会覆盖整个战场（敌人刷新仅 1 万米外）并波及己方；
    //   改为战术级 2000m，与 10kt 当量/反舰定位匹配。
    NuclearWarhead(float yield_J, float mass_kg,
                   float etaKinetic = 0.05f, float radius_m = 2000.f);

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
