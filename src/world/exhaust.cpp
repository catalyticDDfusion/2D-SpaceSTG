#include "exhaust.h"
#include "AreaDamage.h"

namespace exhaust {

void applyArmorDamage(const std::vector<ArmorSystem*>& targets,
                      const std::vector<sf::Vector2f>& targetVelocities,
                      sf::Vector2f origin, sf::Vector2f axisDir,
                      float tanO, float tanH, float jetPower,
                      ParticleSystem* particles, float dt) {
    if (targets.empty()) return;
    AreaDamage::ProcessExhaust(origin, axisDir, tanO, tanH,
                               jetPower, dt, targets, targetVelocities, particles);
}

bool thrustSoundActive(float waterFlow) {
    return waterFlow > 0.f;
}

} // namespace exhaust
