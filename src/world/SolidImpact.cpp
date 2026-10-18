#include "SolidImpact.h"
#include "../system/armor/ArmorCollision.h"
#include "music.h"  // SoundEffectPlayer (命中音)
#include "core/Constants.h"   // Const::PI
#include <functional>
#include <cmath>
#include <array>
#include <algorithm>
#include <random>

namespace {


// 破片生成参数（ArmorFragmentation 输出 → 弹射物）
constexpr float LIFETIME_K   = 0.003f;       // lifetime = k * √E_kinetic
constexpr float MIN_MASS_KG  = ArmorFrag::MIN_FRAG_MASS_KG;  // 0.5g 下限（与物理侧同口径）
constexpr float FRAG_SPAWN_OFFSET_M = 0.01f; // 出生点沿速度外移 1cm, 避开 t=0 自击

// 破片中立全伤 owner：异于 玩家0/敌1/残骸−1，故对任何装甲目标 owner 都不相等
// → 在"owner≠目标 才命中"规则下天然全伤（含残骸）；且 −2≠−2 破片互不打（本不互打）。
constexpr int FRAG_NEUTRAL_OWNER = -2;

// ── 炮弹弹头引爆（引信层 → 弹头，同 Missile::detonate 的唯一桥梁）──
// 只把弹体数据填进 context；炸什么 / 生成什么弹丸由 detonateWarhead 按 kind 决定。
// 定时（就弹丸当前位置）与碰炸（命中点后退炸高）两条引信共用本函数。
void detonateShell(const WarheadDef& def, sf::Vector2f boom,
                   sf::Vector2f velocity, sf::Vector2f flightDir, int ownerType,
                   float radius_m, float mass_kg,
                   const std::vector<ArmorSystem*>& armorTargets,
                   IProjectileSink* projectiles) {
    DetonationContext ctx{
        boom, velocity, flightDir, ownerType,
        radius_m * 2.f, mass_kg,
        armorTargets, projectiles
    };
    detonateWarhead(def, ctx);
}

// ── 破片生成器：把一批命中变成破片实体（弹丸的 / 破片的，共用同一套）──
// ★ 破片命中与弹丸命中走完全相同的机制 —— 级联（n 次破片）由调用方反复喂入新命中自然产生。
//   本函数不做物理判定：每条 HitInfo 的 ArmorFrag::Output 已由碰撞核算好，
//   这里只按 5-20 片/源、等质量、速度按总动能归一地生成。
// 终止：eImpact < 20 J 不生成；源质量/能量为 0 不生成；单片 < MIN_MASS_KG 不生成。
void spawnFragmentsFrom(const std::vector<HitInfo>& hits,
                        std::vector<Bullet>& fragments,
                        std::mt19937& rng, int& bulletId) {
    for (const auto& hi : hits) {
        if (hi.warhead) continue;   // 战斗部弹不产甲板破片（侵彻没发生）
        if (!hi.projMaterial || !hi.plateMaterial || hi.impactSpeed_mps < 1.f) continue;

        // 能量阈值: <20J 不生成
        float projMass = CylinderMassKg(hi.projMaterial->density,
                                       hi.projRadius_m, hi.projLength_m);
        float eImpact = 0.5f * projMass * hi.impactSpeed_mps * hi.impactSpeed_mps;
        if (eImpact < 20.f) continue;

        const auto& result = hi.fragOutput;

        // ── 甲片法向（朝射击者）/ 舰内方向 / 相对弹道方向 ──
        const auto& plate = hi.armor->GetPlates()[hi.plateIndex];
        sf::Vector2f edge = plate.localB - plate.localA;
        sf::Vector2f nl(edge.y, -edge.x);
        float nLen = std::sqrt(nl.x * nl.x + nl.y * nl.y);
        sf::Vector2f normal = (nLen > 1e-6f)
            ? hi.armor->LocalToWorld(nl / nLen)
                  - hi.armor->LocalToWorld(sf::Vector2f(0.f, 0.f))
            : -hi.incomingDir;
        if (normal.x * hi.incomingDir.x + normal.y * hi.incomingDir.y > 0.f)
            normal = -normal;                    // 朝外(朝射击者)
        const sf::Vector2f intoShip = -normal;

        sf::Vector2f relDir = hi.relativeDir;
        float rl2 = relDir.x * relDir.x + relDir.y * relDir.y;
        if (rl2 < 1e-8f) relDir = hi.incomingDir;
        else             relDir /= std::sqrt(rl2);
        const sf::Vector2f frontDir = -relDir;   // 朝射击者
        const sf::Vector2f backDir  =  relDir;   // 朝舰内

        // 片数 5-20 随机（每个源独立）
        auto pickCount = [&]() {
            const int span = ArmorFrag::Cfg::N_FRAG_MAX - ArmorFrag::Cfg::N_FRAG_MIN + 1;
            return ArmorFrag::Cfg::N_FRAG_MIN
                 + static_cast<int>(rng() % static_cast<unsigned>(span));
        };

        // ── 一组破片：等质量；速度按总动能归一 ──
        auto spawnGroup = [&](int count, float totalMass, float totalEnergy,
                              float sigmaAngle, float maxAngle,
                              sf::Vector2f baseDir, int ownerType) {
            if (count <= 0 || totalMass <= 0.f || totalEnergy <= 0.f) return;
            const float mPiece = totalMass / static_cast<float>(count);
            if (mPiece < MIN_MASS_KG) return;

            float bl = std::sqrt(baseDir.x * baseDir.x + baseDir.y * baseDir.y);
            if (bl < 1e-6f) return;
            baseDir /= bl;

            const float vBase = std::sqrt(2.f * totalEnergy / totalMass);
            std::normal_distribution<float> velDist(vBase, vBase * ArmorFrag::Cfg::VEL_SIGMA);
            std::normal_distribution<float> angDist(0.f, std::max(sigmaAngle, 1e-4f));

            std::array<float, ArmorFrag::Cfg::N_FRAG_MAX> speeds{};
            float sum = 0.f;
            for (int i = 0; i < count; ++i) {
                const float vv = std::clamp(velDist(rng), 0.05f, 2.f * vBase);
                speeds[i] = vv;
                sum += 0.5f * mPiece * vv * vv;
            }
            if (sum <= 1e-9f) return;
            const float scale = std::sqrt(totalEnergy / sum);

            for (int i = 0; i < count; ++i) {
                const float vel = speeds[i] * scale;
                const float ang = std::clamp(angDist(rng), -maxAngle, maxAngle);
                const float c = std::cos(ang), s = std::sin(ang);
                sf::Vector2f dir(baseDir.x * c - baseDir.y * s,
                                 baseDir.x * s + baseDir.y * c);

                sf::Vector2f fragVel = dir * vel + hi.armor->GetVelocity();
                const float eFrag = 0.5f * mPiece * vel * vel;
                const float lifetime = std::clamp(LIFETIME_K * std::sqrt(eFrag), 0.05f, 3.0f);

                const float speedRatio = std::clamp(vel / 3000.f, 0.f, 1.f);
                sf::Color fragColor(
                    static_cast<uint8_t>(200 + 55 * speedRatio),
                    static_cast<uint8_t>(80 + 140 * speedRatio),
                    static_cast<uint8_t>(20 + 40 * speedRatio));

                // 圆柱质量口径：m = ρ·π·r²·L，碎片 L≈R
                const float fragR = std::cbrt(mPiece / (Const::PI * hi.plateMaterial->density));
                sf::Vector2f spawnPos = hi.worldPoint + dir * FRAG_SPAWN_OFFSET_M;
                fragments.emplace_back(
                    spawnPos, fragVel, bulletId++,
                    hi.plateMaterial, fragR, fragR,
                    ownerType, fragColor, lifetime);
            }
        };

        // ── 破片锥：前/后按面积比，总片数 5-20 ──
        const float mCone = result.coneMassFront_kg + result.coneMassBack_kg;
        if (mCone > 0.f && result.coneVelocity_mps > 0.f) {
            const int n = pickCount();
            const float fracFront = result.coneMassFront_kg / mCone;
            int nFront = static_cast<int>(std::lround(static_cast<float>(n) * fracFront));
            nFront = std::clamp(nFront, 0, n);
            const int nBack = n - nFront;
            const float vC = result.coneVelocity_mps;
            if (nFront > 0)
                spawnGroup(nFront, result.coneMassFront_kg,
                           0.5f * result.coneMassFront_kg * vC * vC,
                           result.coneAngle_rad, 3.f * result.coneAngle_rad,
                           frontDir, FRAG_NEUTRAL_OWNER);
            if (nBack > 0)
                spawnGroup(nBack, result.coneMassBack_kg,
                           0.5f * result.coneMassBack_kg * vC * vC,
                           result.coneAngle_rad, 3.f * result.coneAngle_rad,
                           backDir, FRAG_NEUTRAL_OWNER);
        }

        // ── 冲塞：穿透分支的后向破片 ──
        if (result.plugMass_kg > 0.f && result.plugVelocity_mps > 0.f) {
            const int n = pickCount();
            spawnGroup(n, result.plugMass_kg,
                       0.5f * result.plugMass_kg * result.plugVelocity_mps * result.plugVelocity_mps,
                       result.plugAngle_rad, 3.f * result.plugAngle_rad,
                       backDir, FRAG_NEUTRAL_OWNER);
        }

        // ── 崩落：背面 scab，朝舰内 ──
        if (result.hasSpall && result.spallMass_kg > 0.f && result.spallVelocity_mps > 0.f) {
            const int n = pickCount();
            spawnGroup(n, result.spallMass_kg,
                       0.5f * result.spallMass_kg * result.spallVelocity_mps * result.spallVelocity_mps,
                       0.5f * result.spallAngle_rad, result.spallAngle_rad,
                       intoShip, FRAG_NEUTRAL_OWNER);
        }

        // 气体冲量：全额 I_gas 只用于核爆超压途径（≥100kN·s 才累进）；
        //   甲片/船体拿 0.1/0.5 份额，永远施加，不受 100k 门影响。
        const float iGas   = result.plasmaImpulse_Ns;
        const float iPlate = iGas * (result.penetrated ? 0.1f : 0.5f);
        hi.armor->AddNukeImpulse(hi.plateIndex, iPlate, iGas, result.heat_J,
                                 hi.incomingDir, hi.worldPoint);
    }
}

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

    // 战斗部生成弹丸的输出端口（动能蜕皮 → w.bullets；将来破片弹同一条路）
    BulletSink sink(w.bullets, w.bulletId);

    // ── 导弹：近炸(自决) + 碰炸(委托板级求交) ──
    for (auto& m : m_missiles) {
        if (m.isDead()) continue;
        if (!m.m_target || m.m_target->isDead()) continue;

        ArmorSystem* tgtArmor = m.m_target->getArmorSystem();
        if (!tgtArmor) continue;

        // 近炸引信自决：命中即空爆，本帧不再走碰炸
        if (m.resolveProximityFuse(allTargets, &sink, dt)) continue;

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

                // 不分弹种：核爆还是蜕皮成钢柱由战斗部决定
                m.detonate(worldHit, flightDir, allTargets, &sink);
            }
        }
    }

    // ── 弹丸定时引信：本 tick 内归零 → 在归零时刻的位置引爆（无板级几何）──
    // ★ 每 tick 每弹只减一次（不能放 ProcessFrameFiltered：同弹会被多路调用）；
    //   两段式是先收集再引爆 —— 引爆会让弹头往 m_bullets 追加弹丸，遍历中不能炸。
    struct FuseBoom { int idx; sf::Vector2f pos; };
    std::vector<FuseBoom> fuses;
    for (int i = 0; i < static_cast<int>(m_bullets.size()); ++i) {
        Bullet& b = m_bullets[i];
        if (!b.hasWarhead() || b.fuseTimer() <= 0.f) continue;
        const float rem = b.fuseTimer();          // 本 tick 起点剩余秒数
        if (rem > dt) { b.setFuseTimer(rem - dt); continue; }

        // 归零发生在本 tick 内 → 线性插值出确切爆点（误差从一帧位移降到 ~0）
        fuses.push_back({i, b.GetPosition() + b.GetVelocity() * rem});
    }
    for (const auto& fb : fuses) {
        Bullet& b = m_bullets[fb.idx];            // ★ 每次重新取（上一次引爆可能已 realloc）
        b.Kill(fb.pos);
        // 后续可能 realloc → 先把弹体数据拷出来
        const WarheadDef* def  = b.warhead();
        const sf::Vector2f vel = b.GetVelocity();
        const int   owner = b.getOwnerType();
        const float rad   = b.GetRadius();
        const float mass  = b.GetMass();
        sf::Vector2f dir = vel;
        const float len2 = dir.x * dir.x + dir.y * dir.y;
        dir = (len2 > 0.0001f) ? dir / std::sqrt(len2) : sf::Vector2f(1.f, 0.f);
        detonateShell(*def, fb.pos, vel, dir, owner, rad, mass, allTargets, &sink);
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
    // 先 reserve 再逐路 insert —— HitInfo 内嵌 fragOutput、单条较大，扩容即整份搬运。
    std::vector<HitInfo> allHits;
    allHits.reserve(hits_playerToEnemy.size() + hits_enemyToPlayer.size()
                  + hits_playerToWreck.size() + hits_enemyToWreck.size());
    allHits.insert(allHits.end(), hits_playerToEnemy.begin(), hits_playerToEnemy.end());
    allHits.insert(allHits.end(), hits_enemyToPlayer.begin(), hits_enemyToPlayer.end());
    allHits.insert(allHits.end(), hits_playerToWreck.begin(), hits_playerToWreck.end());
    allHits.insert(allHits.end(), hits_enemyToWreck.begin(), hits_enemyToWreck.end());

    // ── 弹丸碰炸引信：命中点沿飞行方向后退炸高 → 引爆 ──
    // ★ 伤害已由碰撞核跳过（带弹头的弹只报命中点）；弹丸本身在核内已定格。
    for (const auto& hi : allHits) {
        if (!hi.warhead) continue;
        const sf::Vector2f boom = hi.worldPoint - hi.incomingDir * hi.burstHeight_m;
        // 爆速用撞击相对速度（炮弹速度远高于目标船速，差异可忽略）
        detonateShell(*hi.warhead, boom, hi.incomingDir * hi.impactSpeed_mps,
                      hi.incomingDir, hi.ownerType, hi.projRadius_m,
                      CylinderMassKg(hi.projMaterial->density, hi.projRadius_m, hi.projLength_m),
                      allTargets, &sink);
    }

    // ── 一次破片：弹丸命中 ──
    spawnFragmentsFrom(allHits, m_fragments, w.rng, w.bulletId);

    // ── 破片 vs 装甲（同帧多轮级联）；破片 owner −2 中立全伤 → 能打双方存活 + 残骸 ──
    //   每轮：全部破片撞一次装甲 → 把本轮命中喂回同一个生成器 → 直到某一轮不再产出新破片。
    //   ⇒ 破片命中后的机制与弹丸完全一致；级联深度 n 由物理自己决定，不设数量闸门。
    //   ★ 每轮重扫全部破片是安全的：存活但未命中的破片位姿在本帧内不变（位姿推进在帧末），
    //     重扫结果必然相同（只是白跑）；已命中的破片 IsAlive()==false 会自动跳过。
    if (!m_fragments.empty()) {
        CollisionSystem fragCs;
        std::function<bool(const Bullet&)> fragFilter = [](const Bullet&) { return true; };
        std::vector<HitInfo> fragHits;      // 跨轮复用容量
        for (;;) {
            const auto fragsBefore = m_fragments.size();

            fragHits.clear();
            auto hitsEnemy  = fragCs.ProcessFrameFiltered(m_fragments, enemyArmors,  fragFilter, dt);
            auto hitsPlayer = fragCs.ProcessFrameFiltered(m_fragments, playerArmors, fragFilter, dt);
            auto hitsWreck  = fragCs.ProcessFrameFiltered(m_fragments, wreckArmors,  fragFilter, dt);
            fragHits.reserve(hitsEnemy.size() + hitsPlayer.size() + hitsWreck.size());
            fragHits.insert(fragHits.end(), hitsEnemy.begin(),  hitsEnemy.end());
            fragHits.insert(fragHits.end(), hitsPlayer.begin(), hitsPlayer.end());
            fragHits.insert(fragHits.end(), hitsWreck.begin(),  hitsWreck.end());

            spawnFragmentsFrom(fragHits, m_fragments, w.rng, w.bulletId);

            if (m_fragments.size() == fragsBefore) break;   // 本轮未产出新破片 → 级联结束
        }
    }
}

}  // namespace solidImpact
