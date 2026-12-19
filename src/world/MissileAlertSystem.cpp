#include "MissileAlertSystem.h"
#include "BattleWorld.h"
#include "aimBox.h"
#include "core/audio/music.h"

namespace {

constexpr const char* kBeepBufferName = "missile_warning";

struct BeepTier {
    float interval_s;
    float volume;
};

// 档位表下标 = ThreatMark 枚举值：None/Tracked/CiwsCandidate/Intercepted/CiwsTarget。
constexpr BeepTier kBeepTiers[] = {
    {0.f, 0.f},      // None：不响
    {1.00f, 16.f},   // Tracked：缓慢低音量
    {0.65f, 26.f},   // CiwsCandidate
    {0.42f, 38.f},   // Intercepted
    {0.25f, 52.f},   // CiwsTarget：急促高音量
};

}  // namespace

void MissileAlertSystem::reset() {
    m_level = 0;
    m_timer = 0.f;
}

void MissileAlertSystem::update(float deltaTime, const BattleWorld& world) {
    if (!world.player || world.player->isDead() || world.player->isWreck()) {
        reset();
        return;
    }

    const FireControl& fc = world.player->fireControl();
    ThreatMark highest = ThreatMark::None;
    for (const Missile& m : world.missiles) {
        if (m.isDead() || m.ownerType != 1 || m.isInterceptor()) continue;
        const ThreatMark mark = enemyMissileMark(fc, m);
        if (static_cast<int>(mark) > static_cast<int>(highest)) highest = mark;
    }

    const int level = static_cast<int>(highest);
    if (level == static_cast<int>(ThreatMark::None)) {
        reset();
        return;
    }

    if (level != m_level) {
        m_level = level;
        m_timer = 0.f;   // 进入威胁 / 档位变化：下一帧立即发一声
    }

    m_timer -= deltaTime;
    if (m_timer > 0.f) return;

    const BeepTier& tier = kBeepTiers[level];
    if (tier.interval_s > 0.f) {
        SoundEffectPlayer::getInstance().play(kBeepBufferName, tier.volume, 1.f);
        m_timer = tier.interval_s;
    } else {
        m_timer = 0.f;
    }
}
