#include "EntityCleanup.h"
#include "FireControl.h"
#include <algorithm>

namespace {

// 对每艘【存活】舰的火控各调一次（玩家 + 活敌舰；残骸不开火也不再跟踪）。
template <class Fn>
void forEachLiveFireControl(BattleWorld& world, Fn&& fn) {
    if (world.player) fn(world.player->fireControl());
    for (auto& enemy : world.enemies) {
        if (!enemy.isDead()) fn(enemy.fireControl());
    }
}

}  // namespace

// ============================================================
// run — 物理阶段末回收（render 之前，顺序即契约）
// ============================================================
// 步骤之间有强顺序依赖，整段不可重排：

void entityCleanup::run(BattleWorld& world) {
    world.bullets.erase(std::remove_if(world.bullets.begin(), world.bullets.end(),
        [](const Bullet& b) { return !b.active; }), world.bullets.end());

    world.fragments.erase(std::remove_if(world.fragments.begin(), world.fragments.end(),
        [](const Bullet& f) { return !f.active; }), world.fragments.end());

    for (auto it = world.enemies.begin(); it != world.enemies.end(); ++it) {
        if (it->isDead() && !it->isWreck()) {
            for (auto& m : world.missiles) {
                if (m.m_target == &(*it)) m.m_target = nullptr;
            }
            if (world.player && world.player->fireControl().lockedShip() == &(*it)) {
                world.player->fireControl().unlockShip();
            }
            it->becomeWreck();   // 敌死亡 → 永久残骸(不 erase)
        }
    }

    for (auto& m : world.missiles) {
        if (m.isDead()) continue;
        if (m.m_target && m.m_target->isDead()) {
            if (m.isInterceptor()) {
                m.m_targetDied = true;   // 触发 3s 自毁倒计时（Missile::update 消费）
            }
            m.m_target = nullptr;
        }
    }

    // ★ 以下两步都在 erase 导弹【之前】
    forEachLiveFireControl(world, [](FireControl& fc) { fc.cleanupDeadTracks(); });
    if (world.player)
        world.player->fireControl().updateBatches(world.missiles,
                                                  world.player->hardware());
    for (auto& enemy : world.enemies) {
        if (!enemy.isDead())
            enemy.fireControl().updateBatches(world.missiles, enemy.hardware());
    }

    // 甲片被外部击穿而死的导弹，补发破片云。
    for (auto& m : world.missiles) {
        if (!m.isDestroyed() && m.isDead() && m.getPropellantMass() > 0.f) {
            m.destroy();
        }
    }
    world.missiles.remove_if([](const Missile& m) { return m.isDead(); });
}
