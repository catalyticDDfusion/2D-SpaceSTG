#include "SolidImpact.h"
#include "core/Constants.h"   // Const::PI
#include "../system/armor/ArmorCollision.h"
#include "../system/weapon/warhead/KineticWarhead.h"
#include "music.h"  // SoundEffectPlayer (命中音)
#include <functional>
#include <cmath>
#include <array>
#include <algorithm>
#include <random>

namespace {

// 曳光半宽（由弹丸尺寸分配，上限 = 子弹曳光(4)的一半）
constexpr float PROJ_TRACER_SCALE = 80.f;
constexpr float PROJ_TRACER_MIN   = 0.5f;
constexpr float PROJ_TRACER_MAX   = 2.f;

// 破片生成参数（ArmorFragmentation 输出 → 弹射物）
constexpr float MASS_SIGMA   = 0.7f;         // log10 空间 σ (放宽质量随机范围)
constexpr float LIFETIME_K   = 0.003f;       // lifetime = k * √E_kinetic
constexpr float MIN_MASS_KG  = 5e-6f;        // 0.005g 下限
constexpr int   MAX_FRAGS    = 300;          // 全局破片上限
constexpr float FRAG_SPAWN_OFFSET_M = 0.01f; // 出生点沿速度外移 1cm, 避开 t=0 自击

// 破片中立全伤 owner：异于 玩家0/敌1/残骸−1，故对任何装甲目标 owner 都不相等
// → 在"owner≠目标 才命中"规则下天然全伤（含残骸）；且 −2≠−2 破片互不打（本不互打）。
constexpr int FRAG_NEUTRAL_OWNER = -2;

}  // namespace

namespace solidImpact {

// ── 装甲目标集合装配（核爆口径的唯一出处，见 SolidImpact.h）──
ArmorTargets ArmorTargets::build(World& w) {
    ArmorTargets t;
    t.enemy  = w.enemyShipArmors;
    t.player = w.playerShipArmors;
    t.wreck  = w.wreckShipArmors;

    // 导弹装甲按阵营并入左右两路（导弹无残骸，故 wreck 不参与）
    for (auto& m : w.missiles) {
        if (m.isDead()) continue;
        if (m.ownerType != 0)
            t.enemy.push_back(&m.getArmor());
        else
            t.player.push_back(&m.getArmor());
    }

    // 扫场目标 = 三路并集。★ 顺序保持 enemy + player + wreck（wreck 未并入存活侧，
    //   故不会重复计数）。
    t.all.reserve(t.enemy.size() + t.player.size() + t.wreck.size());
    t.all.insert(t.all.end(), t.enemy.begin(),  t.enemy.end());
    t.all.insert(t.all.end(), t.player.begin(), t.player.end());
    t.all.insert(t.all.end(), t.wreck.begin(),  t.wreck.end());
    return t;
}

void run(World& w, float dt) {
    auto& m_bullets   = w.bullets;
    auto& m_fragments = w.fragments;
    auto& m_missiles  = w.missiles;

    // ── 装甲目标列表：一次装配，弹丸-甲片判定与核爆扫场共用 ──
    // 非 const：ProcessFrameFiltered 收 non-const 引用（它会写命中结果回去）。
    ArmorTargets targets = ArmorTargets::build(w);
    std::vector<ArmorSystem*>& enemyArmors  = targets.enemy;
    std::vector<ArmorSystem*>& playerArmors = targets.player;
    std::vector<ArmorSystem*>& wreckArmors  = targets.wreck;
    const std::vector<ArmorSystem*>& allTargets = targets.all;

    // ── 导弹：近炸(自决) + 碰炸(委托板级求交) ──
    for (auto& m : m_missiles) {
        if (m.isDead()) continue;
        if (!m.m_target || m.m_target->isDead()) continue;

        ArmorSystem* tgtArmor = m.m_target->getArmorSystem();
        if (!tgtArmor) continue;

        // 近炸引信自决：命中即空爆，本帧不再走碰炸
        if (m.resolveProximityFuse(allTargets, m_missiles)) continue;

        // ── 碰炸：Swept AABB 粗筛（半宽 = max(2×弹长, |v*dt|)）──
        sf::FloatRect missileAABB = m.GetSweptAABB(dt);
        auto opt = missileAABB.findIntersection(tgtArmor->GetAABB());
        if (!opt.has_value()) continue;

        sf::Vector2f lp  = tgtArmor->WorldToLocal(m.getPosition());
        sf::Vector2f lp2 = tgtArmor->WorldToLocal(m.getPosition() + m.getVelocity());
        sf::Vector2f lv  = lp2 - lp;

        struct Raw { float t; int idx; sf::Vector2f lp; };
        // ★ 栈上定长缓冲：避免每颗导弹堆分配 + sort
        std::array<Raw, 16> rawBuf;
        int nRaw = 0;

        const auto& plates = tgtArmor->GetPlates();
        for (int i = 0; i < static_cast<int>(plates.size()); ++i) {
            if (plates[i].IsDestroyed()) continue;
            HitResult hr = LineSegmentIntersect(lp, lv, plates[i].localA, plates[i].localB);
            if (hr.hit && nRaw < 16) rawBuf[nRaw++] = {hr.time, i, hr.localPoint};
        }

        if (nRaw > 0) {
            std::sort(rawBuf.begin(), rawBuf.begin() + nRaw,
                [](const Raw& a, const Raw& b) { return a.t < b.t; });
            const auto& first = rawBuf[0];
            float speed = std::sqrt(m.getVelocity().x * m.getVelocity().x
                                  + m.getVelocity().y * m.getVelocity().y);
            bool detonateNow = false;

            if (first.t < 0.f) {
                detonateNow = true;
            } else if (first.t <= 1.f && speed > 0.0001f) {
                float distToHit = first.t * speed;
                if (distToHit <= m.m_contactStandoff) detonateNow = true;
            }

            if (detonateNow) {
                sf::Vector2f worldHit = tgtArmor->LocalToWorld(first.lp);
                sf::Vector2f flightDir = m.getVelocity();
                float len2 = flightDir.x * flightDir.x + flightDir.y * flightDir.y;
                if (len2 > 0.0001f) flightDir /= std::sqrt(len2);
                else flightDir = {1.f, 0.f};

                m.position = worldHit - flightDir * m.m_contactStandoff;

                if (m.m_warhead && m.m_warhead->isKinetic()) {
                    // ★ 动能弹即导弹本体：命中后蜕皮成"等宽铁柱"投射物，走 CollisionSystem 子弹管线。
                    //   此刻它不再是导弹——直接进 w.bullets 的弹射物途径，与本导弹再无关系。
                    const auto* kw = static_cast<const KineticWarhead*>(m.m_warhead.get());
                    float angle = std::atan2(flightDir.y, flightDir.x) * 180.f / Const::PI;
                    float radius = m.getBodyWidth() * 0.5f;
                    float length = m.getTotalMass()
                                 / (Const::PI * radius * radius * kw->projMaterial->density);
                    m_bullets.emplace_back(
                        worldHit,
                        m.getVelocity(),
                        w.bulletId++,
                        kw->projMaterial,
                        radius,
                        length,
                        m.ownerType,
                        sf::Color::White,
                        angle,
                        0.5f,
                        std::clamp(radius * PROJ_TRACER_SCALE,
                                   PROJ_TRACER_MIN, PROJ_TRACER_MAX)
                    );
                    m.destroy();
                } else {
                    m.detonate(allTargets, m_missiles);
                }
            }
        }
    }

    // ── 弹丸-装甲 (CollisionSystem 板级侵彻 + 破片参数) ──
    CollisionSystem cs;
    std::function<bool(const Bullet&)> playerBulletFilter = [](const Bullet& b) {
        return b.getOwnerType() == 0;
    };
    auto hits_playerToEnemy = cs.ProcessFrameFiltered(m_bullets, enemyArmors, playerBulletFilter, dt);

    std::function<bool(const Bullet&)> enemyBulletFilter = [](const Bullet& b) {
        return b.getOwnerType() != 0;
    };
    auto hits_enemyToPlayer = cs.ProcessFrameFiltered(m_bullets, playerArmors, enemyBulletFilter, dt);
    // 命中音效：每个命中播一次
    for (int i = 0; i < static_cast<int>(hits_enemyToPlayer.size()); ++i)
        SoundEffectPlayer::getInstance().play("hit", 5.f, 5.f);

    // ── 残骸命中：残骸 owner −1 ≠ 任何弹 owner → 双方弹丸都能打（玩家/敌各一 pass）──
    // 己方活舰免伤由"仅喂对方存活列表"保持；残骸是中立目标，两类弹都测。
    auto hits_playerToWreck = cs.ProcessFrameFiltered(m_bullets, wreckArmors, playerBulletFilter, dt);
    auto hits_enemyToWreck  = cs.ProcessFrameFiltered(m_bullets, wreckArmors, enemyBulletFilter, dt);

    // ── 破片生成 (来自 ArmorFragmentation 物理模型) ──
    // 合并四路命中结果（玩家/敌 × 存活/残骸）
    auto allHits = hits_playerToEnemy;
    allHits.insert(allHits.end(), hits_enemyToPlayer.begin(), hits_enemyToPlayer.end());
    allHits.insert(allHits.end(), hits_playerToWreck.begin(), hits_playerToWreck.end());
    allHits.insert(allHits.end(), hits_enemyToWreck.begin(), hits_enemyToWreck.end());

    for (const auto& hi : allHits) {
        if (!hi.projMaterial || !hi.plateMaterial || hi.impactSpeed_mps < 1.f) continue;

        // 能量阈值: <20J 不生成
        float projMass = CylinderMassKg(hi.projMaterial->density,
                                       hi.projRadius_m, hi.projLength_m);
        float eImpact = 0.5f * projMass * hi.impactSpeed_mps * hi.impactSpeed_mps;
        if (eImpact < 20.f) continue;

        // 已达上限，跳过
        if (static_cast<int>(m_fragments.size()) >= MAX_FRAGS) break;

        const auto& result = hi.fragOutput;

        // ── 破片生成辅助 lambda ──
        auto spawnFrags = [&](int count, float medianMass, float medianVel,
                              float coneAngle, sf::Vector2f baseDir,
                              int ownerType) {
            if (count <= 0 || medianMass <= 0.f || medianVel <= 0.f) return;

            float sigmaAngle = coneAngle / 2.f;   // 2σ = coneAngle
            std::normal_distribution<float> angleDist(0.f, sigmaAngle);
            std::lognormal_distribution<float> massDist(
                std::log(medianMass), MASS_SIGMA);
            std::normal_distribution<float> velDist(medianVel, medianVel * 0.35f);

            for (int i = 0; i < count; ++i) {
                if (static_cast<int>(m_fragments.size()) >= MAX_FRAGS) break;

                float m = massDist(w.rng);
                if (m < std::max(medianMass * 0.1f, MIN_MASS_KG)) continue;   // 质量截断

                float ang = std::clamp(angleDist(w.rng), -coneAngle, coneAngle);
                float vel = std::max(velDist(w.rng), 10.f);

                float c = std::cos(ang), s = std::sin(ang);
                sf::Vector2f dir(
                    baseDir.x * c - baseDir.y * s,
                    baseDir.x * s + baseDir.y * c);

                sf::Vector2f fragVel = dir * vel + hi.armor->GetVelocity();

                float eFrag = 0.5f * m * vel * vel;
                float lifetime = std::clamp(LIFETIME_K * std::sqrt(eFrag), 0.05f, 3.0f);

                float speedRatio = std::clamp(vel / 3000.f, 0.f, 1.f);
                sf::Color fragColor(
                    static_cast<uint8_t>(200 + 55 * speedRatio),
                    static_cast<uint8_t>(80 + 140 * speedRatio),
                    static_cast<uint8_t>(20 + 40 * speedRatio));

                // 碎片近似球形: L≈R≈∛(m/ρ)
                float fragR = std::cbrt(m / hi.plateMaterial->density);
                // ★ 生成点沿自身速度方向外移 FRAG_SPAWN_OFFSET_M（避 t=0 自击）
                sf::Vector2f spawnPos = hi.worldPoint + dir * FRAG_SPAWN_OFFSET_M;
                m_fragments.emplace_back(
                    spawnPos, fragVel, w.bulletId++,
                    hi.plateMaterial, fragR, fragR,
                    ownerType, fragColor, -1e9f, lifetime,
                    std::clamp(fragR * PROJ_TRACER_SCALE,
                               PROJ_TRACER_MIN, PROJ_TRACER_MAX));
            }
        };

        // ── 前向喷射 (反弹回射击者方向) ──
        sf::Vector2f backDir = -hi.incomingDir;  // 反方向
        spawnFrags(result.ejectaCountForward,
                   result.ejectaMedianMass_kg,
                   result.ejectaVelocity_mps,
                   result.ejectaAngleForward_rad,
                   backDir, FRAG_NEUTRAL_OWNER);

        // ── 后向喷射 (穿透后向内飞) ──
        if (result.ejectaCountBackward > 0) {
            spawnFrags(result.ejectaCountBackward,
                       result.ejectaMedianMass_kg,
                       result.ejectaVelocity_mps,
                       result.ejectaAngleBackward_rad,
                       hi.incomingDir, FRAG_NEUTRAL_OWNER);
        }

        // ── 崩落 (未穿透时, 背板向内飞) ──
        if (result.hasSpall && result.spallCount > 0) {
            spawnFrags(result.spallCount,
                       result.spallMass_kg / static_cast<float>(result.spallCount),
                       result.spallVelocity_mps,
                       result.spallAngle_rad,
                       hi.incomingDir, FRAG_NEUTRAL_OWNER);
        }
    }

    // ── 破片 vs 装甲 (同帧碰撞)；破片 owner −2 中立全伤 → 能打双方存活 + 残骸 ──
    if (!m_fragments.empty()) {
        CollisionSystem fragCs;
        std::function<bool(const Bullet&)> fragFilter = [](const Bullet&) { return true; };
        fragCs.ProcessFrameFiltered(m_fragments, enemyArmors, fragFilter, dt);
        fragCs.ProcessFrameFiltered(m_fragments, playerArmors, fragFilter, dt);
        fragCs.ProcessFrameFiltered(m_fragments, wreckArmors, fragFilter, dt);
    }
}

}  // namespace solidImpact
