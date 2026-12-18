#include "NuclearExplosion.h"
#include <algorithm>
#include <cmath>

namespace {

constexpr float kSensorOverloadDuration_s = 0.38f;   // 强光让观察摄像头失控的时长
constexpr float kSensorSpillFraction = 0.25f;        // 爆心在取景外时的余光余量（按画面短边）

} // namespace

// 观察摄像头的强光过载读数：只看当前取景附近的有效核爆，0..1。
float NuclearExplosionSystem::sensorOverload(const sf::FloatRect& viewRect) const {
    float best = 0.f;
    const float spill = std::min(viewRect.size.x, viewRect.size.y) * kSensorSpillFraction;
    for (const Explosion& e : m_explosions) {
        if (e.age >= kSensorOverloadDuration_s) continue;
        const sf::Vector2f c = e.origin + e.visualVelocity * e.age;
        const float dx = std::max({viewRect.position.x - c.x, 0.f,
                                   c.x - (viewRect.position.x + viewRect.size.x)});
        const float dy = std::max({viewRect.position.y - c.y, 0.f,
                                   c.y - (viewRect.position.y + viewRect.size.y)});
        const float dist = std::sqrt(dx * dx + dy * dy);
        if (dist >= spill) continue;
        const float coverage = 1.f - dist / spill;
        const float brightness = std::min(e.sizeScale, 1.f);
        const float left = 1.f - e.age / kSensorOverloadDuration_s;
        best = std::max(best, coverage * brightness * left);
    }
    return best;
}
