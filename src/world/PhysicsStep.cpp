#include "PhysicsStep.h"
#include "ShipShipCollision.h"
#include "exhaust.h"
#include <cstdio>                     // [诊断] 峰值统计 printf
#include "music.h"                    // SoundEffectPlayer
#include "../system/armor/ArmorSystem.h"

// ============================================================
// step — 一帧的物理阶段（段间顺序即契约，见 PhysicsStep.h）
// ============================================================

void PhysicsStep::step(BattleWorld& world,
                       ParticleSystem& particles,
                       SimpleExhaustRenderer& exhaust,
                       ExhaustImpingement& impingement,
                       float dt,
                       bool playerInvincible) {
    // ── 弹道-甲片物理（扫掠窗口 = 本 tick 末将要执行的那一步位移；
    //    起点是弹丸当前位姿，与本帧渲染一致）──
    // 只做编排：收集舰船装甲喂给物理核 SolidImpact；导弹近炸自决在核内触发。
    // ★ sim 活到本函数末尾 —— 下面的核弹手动引爆还要用它，弹头目标装甲只由
    //   solidImpact 装配一处（见 SolidImpact.h 的 ArmorTargets）。
    // ★ 代价：三个舰船装甲列表是【本行时刻的快照】。之后 solidImpact::run 的
    //   核爆区域伤害、以及导弹 update（制导/引爆）都可能让舰船 isDead() 翻转，分路会过期。
    //   当前唯一的下游消费者读的是三路并集（.all），舰船集合本帧不变，故不受影响。
    //   ★ 日后若要拿 sim 的某一路（而非 .all）做后续判定，必须就地重建。
    std::vector<ArmorSystem*> enemyShips;
    for (auto& e : world.enemies)
        if (!e.isDead())
            enemyShips.push_back(&e.armor);
    std::vector<ArmorSystem*> playerShips;
    // ★ 无敌：玩家不进任何伤害目标列表（弹丸/破片/导弹/核爆都只认这份列表），
    //   敌舰与敌方弹丸的判定完全不受影响。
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
    solidImpact::run(sim, dt);

    // ── 船-船撞击（接触在步首检测 → 冲量立即施加 → 本 tick 末的推进把它体现为位移）──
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

    // ── 导弹制导/推力/燃料与自毁计时（位置推进不在这里 → 帧末 updateKinematics）──
    for (auto& missile : world.missiles) {
        missile.setParticles(&particles);
        missile.update(dt);
    }

    // ★ 尾焰渲染器注入必须在 update 之后：分开两次遍历是有意的，不要合并
    for (auto& missile : world.missiles) {
        missile.setExhaustRenderer(&exhaust);
    }

    particles.update(dt);   // 本帧的发射已在上面完成；这里只走寿命与剔除
    SoundEffectPlayer::getInstance().update();

    if (world.player->consumeDetonateNuke())   // 空格：当前位置空爆己方驾束核弹
        detonateBeamNukes(world, sim);

    // ── 尾焰（残骸引擎已死 → 跳过，防幽灵功率继续烧蚀/遮挡）──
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
                // 全体（存活 + 残骸）：尾焰烧蚀与弹丸同规则 —— 对自己阵营无效，
                // 对敌活舰与残骸(−1)都有效。活舰自身不会进此列表。
                eArmors.push_back(&e.armor);
                eVelocities.push_back(e.getVelocity());
            }
            // ★ 非己方导弹：与甲片损伤同一套逻辑 —— ProcessExhaust 逐甲片热剥蚀，
            //   烧穿 FragileBreachThreshold(5%) → Missile::isDead() 自然失效，无需额外接线。
            //   己方导弹免疫自己的尾焰。目标列表语义与 solidImpact::run 一致。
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

        // 尾焰遮挡(阴影): 由烧蚀数据(enemyCenter + sigma)重建遮挡列表
        for (const auto& d : impingement.data())
            m_exhaustOccluders.push_back(ExhaustOccluder{d.enemyCenter, d.sigma_enemy});
    }

    // ── [诊断] Bullet 类实体峰值（弹丸 + 破片，含玩家/敌方全部）──
    //   仅当刷新历史纪录时打印一行，不刷屏；终端最后一行即最高值。
    {
        static int s_maxBullets = 0;
        int n = static_cast<int>(world.bullets.size() + world.fragments.size());
        if (n > s_maxBullets) {
            s_maxBullets = n;
            std::printf("[bullets] peak=%d (bullets=%zu fragments=%zu)\n",
                        n, world.bullets.size(), world.fragments.size());
        }
    }
}

// ============================================================
// detonateBeamNukes — 空格：己方驾束核弹就地空爆
// ============================================================

void PhysicsStep::detonateBeamNukes(BattleWorld& world, solidImpact::World& sim) {
    // ★ 目标装甲每次调用重新装配（不缓存）：两次装配之间导弹 update / 弹丸碰撞结算会让导弹
    //   死掉，死弹不应再进爆炸伤害列表。舰船侧不受影响（本帧集合不变）。
    const std::vector<ArmorSystem*> targets =
        solidImpact::ArmorTargets::build(sim).all;

    solidImpact::BulletSink sink(world.bullets, world.bulletId);

    for (auto& m : world.missiles) {
        if (m.isDead()) continue;
        if (m.ownerType != 0) continue;   // 只引爆己方
        if (m.m_target) continue;         // 有跟踪目标的导弹不归空格管
        m.detonate(targets, &sink);       // 就近空爆（爆心 = 当前位置）
    }
}
