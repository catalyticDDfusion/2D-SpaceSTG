#include "EntityCleanup.h"
#include "FireControl.h"
#include <algorithm>

namespace {

// 对每艘【存活】舰的火控各调一次（玩家 + 活敌舰；残骸不开火也不再跟踪）。
// 「清理死航迹」与「更新批次」是同一批对象、同一套"谁还算活"的规则 ——
// 收在这里，免得同一条遍历规则在下面抄两遍、改一边漏一边。
// 模板：调用点传 lambda，无 std::function 的间接开销。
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
//   1) 弹丸 / 破片：原地 remove_if（值语义，没有旁人持有它们的指针）
//   2) 敌舰死亡 → 先摘掉所有指向它的引用（导弹目标、玩家火控锁定），再 becomeWreck
//      ★ 不 erase：敌舰死后转永久残骸，仅参与渲染与碰撞
//   3) 导弹：跟踪目标已死 → 拦截弹起自毁倒计时、其余清空 m_target（防悬空）
//   4) 所有存活舰的火控：清死航迹 → 更新批次
//   5) 导弹：甲片被外部击穿而死的，补发破片云
//   6) 最后才 missiles.remove_if
// ★ 4) 与 5) 必须早于 6)：它们要遍历 missiles 并对其中元素的指针做判定，
//   erase 之后那些指针全部悬空。日后加步骤，凡是要碰导弹的，一律插在 6) 之前。

void entityCleanup::run(BattleWorld& world) {
    world.bullets.erase(std::remove_if(world.bullets.begin(), world.bullets.end(),
        [](const Bullet& b) { return !b.active; }), world.bullets.end());

    world.fragments.erase(std::remove_if(world.fragments.begin(), world.fragments.end(),
        [](const Bullet& f) { return !f.active; }), world.fragments.end());

    // ── 敌舰：死亡 → 残骸(永久保留, 不再活动, 仅渲染+碰撞) ──
    for (auto it = world.enemies.begin(); it != world.enemies.end(); ++it) {
        if (it->isDead() && !it->isWreck()) {
            // 清除指向该敌舰的导弹目标
            for (auto& m : world.missiles) {
                if (m.m_target == &(*it)) m.m_target = nullptr;
            }
            // 清除 FireControl 锁定目标
            if (world.player && world.player->fireControl().lockedShip() == &(*it)) {
                world.player->fireControl().unlockShip();
            }
            it->becomeWreck();   // 敌死亡 → 永久残骸(不 erase)
        }
    }

    // ── 导弹清理：死目标通知 + 悬空指针清除 ──
    for (auto& m : world.missiles) {
        if (m.isDead()) continue;
        if (m.m_target && m.m_target->isDead()) {
            if (m.isInterceptor()) {
                m.m_targetDied = true;   // 触发 3s 自毁倒计时（Missile::update 消费）
            }
            m.m_target = nullptr;        // 防悬空指针
        }
    }

    // ★ 以下两步都在 erase 导弹【之前】（见函数头 4) 5) 6)）
    forEachLiveFireControl(world, [](FireControl& fc) { fc.cleanupDeadTracks(); });
    forEachLiveFireControl(world, [&world](FireControl& fc) { fc.updateBatches(world.missiles); });

    // 甲片被外部击穿而死的导弹，补发破片云。
    // ★ 唯一例外：「耗尽推进剂」的报废弹安静消失（不放粒子）。
    //   其余两种无粒子死因（错过目标 / 核爆）根本走不到这里 —— 它们已自己置了 m_destroyed。
    for (auto& m : world.missiles) {
        if (!m.isDestroyed() && m.isDead() && m.getPropellantMass() > 0.f) {
            m.destroy();
        }
    }
    world.missiles.remove_if([](const Missile& m) { return m.isDead(); });
}
