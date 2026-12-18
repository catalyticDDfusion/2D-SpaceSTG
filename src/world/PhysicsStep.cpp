#include "PhysicsStep.h"
#include "ShipShipCollision.h"
#include "exhaust.h"
#include "core/audio/music.h"                    // SoundEffectPlayer
#include "../system/armor/ArmorSystem.h"
#include <algorithm>   // std::find（核弹批次连锁）
#include <vector>

// ============================================================
// step — 一帧的物理阶段（段间顺序即契约，见 PhysicsStep.h）
// ============================================================

void PhysicsStep::step(BattleWorld& world,
                       ParticleSystem& particles,
                       HitFlashSystem& hitFlashes,
                       SimpleExhaustRenderer& exhaust,
                       ExhaustImpingement& impingement,
                       float dt,
                       bool playerInvincible) {
    // ── 弹道-甲片物理（扫掠窗口 = 本 tick 末将要执行的那一步位移；
    //    起点是弹丸当前位姿，与本帧渲染一致）──
    // 只做编排：收集舰船装甲喂给物理核 SolidImpact；导弹近炸自决在核内触发。
    // ★ sim 活到本函数末尾 —— 下面的核弹手动引爆还要用它，弹头目标装甲只由
    //   solidImpact 装配一处（见 SolidImpact.h 的 ArmorTargets）。
    std::vector<ArmorSystem*> enemyShips;
    for (auto& e : world.enemies)
        if (!e.isDead())
            enemyShips.push_back(&e.armor);
    std::vector<ArmorSystem*> playerShips;
    if (!playerInvincible && !world.player->isDead())
        playerShips.push_back(&world.player->armor);
    // ★ 残骸装甲（中立目标，owner −1）：双方弹丸/破片/核弹皆可命中 —— 单独一路，
    //    不混入存活侧列表（否则核爆 allTargets 会重复计数）。
    std::vector<ArmorSystem*> wreckShips;
    for (auto& e : world.enemies)
        if (e.isDead())
            wreckShips.push_back(&e.armor);
    if (world.player->isDead())
        wreckShips.push_back(&world.player->armor);

    solidImpact::World sim{
        world.bullets, world.fragments, world.missiles,
        enemyShips, playerShips, wreckShips,
        world.bulletId, world.rng,
    };
    solidImpact::run(sim, dt, hitFlashes);

    {
        // 收集可碰撞舰体（含残骸）→ 物理模块只读遍历、对称施力。玩家/敌 = 有装甲者。
        std::vector<Body*> liveShips;
        liveShips.reserve(world.enemies.size() + 1);
        if (world.player && world.player->getArmorSystem())
            liveShips.push_back(world.player.get());
        for (auto& e : world.enemies)
            if (e.getArmorSystem())
                liveShips.push_back(&e);
        resolveShipShipCollisions(liveShips, dt, playerInvincible);
    }

    for (auto& missile : world.missiles) {
        missile.setParticles(&particles);
        missile.update(dt, world.player->getPosition());
    }

    // ★ 尾焰渲染器注入必须在 update 之后：分开两次遍历是有意的，不要合并
    for (auto& missile : world.missiles) {
        missile.setExhaustRenderer(&exhaust);
    }

    particles.update(dt);
    SoundEffectPlayer::getInstance().update();

    if (world.player->consumeDetonateNuke())   // 空格：当前位置空爆己方驾束核弹
        detonateBeamNukes(world, sim);

    detonateNukeBatch(world, sim);   // 核弹批次连锁（任一发起爆 → 同批全爆）

    m_exhaustOccluders.clear();
    if (!world.player->isWreck()) {
        const auto& t = world.player->m_propulsion.getTelemetry();
        float thrustForce = t.massFlowRate * t.exhaustVelocity;
        float jetPower    = 0.5f * thrustForce * t.exhaustVelocity;

        // 发散角 tan 由 JetExhaust 缓存后复用（不在此重算）：tanH = 伤害唯一的锥角口径；
        // tanO 只喂下面的 ExhaustImpingement（遮挡/渲染），不参与伤害
        sf::Vector2f nPos, backDir;
        if (world.player->plumeNozzle(nPos, backDir)) {   // 无 Nozzle → 无尾焰伤害
            std::vector<ArmorSystem*> eArmors;
            std::vector<sf::Vector2f> eVelocities;
            for (auto& e : world.enemies) {
                eArmors.push_back(&e.armor);
                eVelocities.push_back(e.getVelocity());
            }
            for (auto& m : world.missiles) {
                if (m.isDead() || m.ownerType == 0) continue;
                eArmors.push_back(&m.getArmor());
                eVelocities.push_back(m.getVelocity());
            }
            exhaust::applyArmorDamage(eArmors, eVelocities,
                                      nPos, backDir,
                                      world.player->m_propulsion.getTanH(),
                                      jetPower, &particles, dt);
        }

        impingement.update(*world.player, world.enemies, jetPower, thrustForce,
                           world.player->m_propulsion.getTanO(),
                           world.player->m_propulsion.getTanH());

        for (const auto& d : impingement.data())
            m_exhaustOccluders.push_back(ExhaustOccluder{d.enemyCenter, d.sigma_enemy});
    }

    for (auto& e : world.enemies) { e.armor.UpdateThermal(dt); e.armor.FlushNukeImpulse(); }
    if (world.player) { world.player->armor.UpdateThermal(dt); world.player->armor.FlushNukeImpulse(); }
    for (auto& m : world.missiles) { m.getArmor().UpdateThermal(dt); m.getArmor().FlushNukeImpulse(); }
}


void PhysicsStep::detonateBeamNukes(BattleWorld& world, solidImpact::World& sim) {
    const std::vector<ArmorSystem*> targets =
        solidImpact::ArmorTargets::build(sim).all;

    solidImpact::BulletSink sink(world.bullets, world.bulletId);

    for (auto& m : world.missiles) {
        if (m.isDead()) continue;
        if (m.ownerType != 0) continue;
        if (m.m_target) continue;         // 有跟踪目标的导弹不归空格管
        m.detonate(targets, &sink);       // 就近空爆（爆心 = 当前位置）
    }
}

// 核弹批次连锁：本帧任一枚核弹【起爆】(碰炸/近炸/手动) → 同 batchId 的其余核弹
// 在同一帧、各自当前位置全体起爆。被拦截打爆(destroy)不算起爆，不会引发连锁。
void PhysicsStep::detonateNukeBatch(BattleWorld& world, solidImpact::World& sim) {
    auto isNuke = [](const Missile& m) {
        return m.m_warhead && m.m_warhead->kind == WarheadDef::Kind::Nuclear;
    };

    // ① 只扫本帧已起爆的核弹，收集批次号（不在这一遍里引爆别的弹）
    std::vector<int> batches;
    for (const auto& m : world.missiles) {
        if (!m.hasDetonated() || m.m_batchId < 0 || !isNuke(m)) continue;
        if (std::find(batches.begin(), batches.end(), m.m_batchId) == batches.end())
            batches.push_back(m.m_batchId);
    }
    if (batches.empty()) return;

    // ② 同批其余核弹统一引爆（同帧 = 同时；各枚伤害按枚叠加）
    const std::vector<ArmorSystem*> targets =
        solidImpact::ArmorTargets::build(sim).all;
    solidImpact::BulletSink sink(world.bullets, world.bulletId);
    for (auto& m : world.missiles) {
        if (m.isDead() || m.hasDetonated()) continue;
        if (m.m_batchId < 0 || !isNuke(m)) continue;
        if (std::find(batches.begin(), batches.end(), m.m_batchId) == batches.end()) continue;
        m.detonate(targets, &sink);
    }
}
