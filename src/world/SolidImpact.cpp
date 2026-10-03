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
constexpr float MASS_SIGMA_FRAC = 0.5f;      // σ = 平均质量 × 本值；采样截止 2σ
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
//   本函数不做任何物理判定：每条 HitInfo 的 ArmorFrag::Output 已由碰撞核算好，
//   这里只按 ejecta/spall 的统计量采样出质量 / 速度 / 方向。
// 终止（全部在物理侧，本函数不设任何数量闸门）：
//   ArmorFrag 给出 nFrag = 0（可用质量不足一枚特征碎片）⇒ 三路 spawnFrags 全部早退；
//   eImpact < 20 J ⇒ 单条命中不生成；medianVel <= 0 ⇒ 单路不生成；
//   质量截断（< MIN_MASS_KG）⇒ 逐枚丢弃。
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

        // ── 破片生成辅助 lambda ──
        auto spawnFrags = [&](int count, float medianMass, float medianVel,
                              float coneAngle, float maxAngle,
                              sf::Vector2f baseDir, int ownerType) {
            if (count <= 0 || medianMass <= 0.f || medianVel <= 0.f) return;

            float sigmaAngle = coneAngle / 2.f;   // 2σ = coneAngle
            std::normal_distribution<float> angleDist(0.f, sigmaAngle);
            float sigmaMass = medianMass * MASS_SIGMA_FRAC;   // σ = 平均质量 / 2
            std::normal_distribution<float> massDist(medianMass, sigmaMass);
            std::normal_distribution<float> velDist(medianVel, medianVel * 0.35f);

            for (int i = 0; i < count; ++i) {
                // 截止 2σ：m ∈ [平均质量 − 2σ, 平均质量 + 2σ] = [0, 2·平均质量]
                float m = massDist(rng);
                if (m < medianMass - 2.f * sigmaMass
                 || m > medianMass + 2.f * sigmaMass) continue;
                if (m < MIN_MASS_KG) continue;   // 质量截断

                float ang = std::clamp(angleDist(rng), -maxAngle, maxAngle);
                float vel = velDist(rng);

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

                // ★ 半径必须反解【圆柱】口径：Bullet::GetMass() = ρ·π·r²·L（Material.h 的唯一公式）。
                //   原先写 r = ∛(m/ρ) 会让 ρ·π·r²·L = π·m —— 实际质量是设计质量的 π 倍。
                //   碎片近似球形：L ≈ R。
                float fragR = std::cbrt(m / (Const::PI * hi.plateMaterial->density));
                // ★ 生成点沿自身速度方向外移 FRAG_SPAWN_OFFSET_M（避 t=0 自击）
                sf::Vector2f spawnPos = hi.worldPoint + dir * FRAG_SPAWN_OFFSET_M;
                fragments.emplace_back(
                    spawnPos, fragVel, bulletId++,
                    hi.plateMaterial, fragR, fragR,
                    ownerType, fragColor, lifetime);
            }
        };

        // ── 前向喷射 (超高速撞击≈表面爆炸: 沿甲片法向朝射击者喷出) ──
        //   法向 = 甲片边线垂线 (与 ApplyImpact 同约定 (ey,-ex)), 转到世界后取
        //   朝射击者那一支 (与入射方向反向)。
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
        //   σ = ejectaAngleForward_rad ⇒ 入参 coneAngle = 2σ;
        //   截止 = min(2σ, 90°: 与甲片平行)。
        float fwdCone = 2.f * result.ejectaAngleForward_rad;
        spawnFrags(result.ejectaCountForward,
                   result.ejectaMedianMass_kg,
                   result.ejectaVelocity_mps,
                   fwdCone,
                   std::min(fwdCone, Const::PI * 0.5f),
                   normal, FRAG_NEUTRAL_OWNER);

        // ── 后向喷射 (穿透后向内飞) ──
        if (result.ejectaCountBackward > 0) {
            spawnFrags(result.ejectaCountBackward,
                       result.ejectaMedianMass_kg,
                       result.ejectaVelocity_mps,
                       result.ejectaAngleBackward_rad,
                       result.ejectaAngleBackward_rad,
                       hi.incomingDir, FRAG_NEUTRAL_OWNER);
        }

        // ── 崩落 (未穿透时, 背板向内飞) ──
        if (result.hasSpall && result.spallCount > 0) {
            spawnFrags(result.spallCount,
                       result.spallMass_kg / static_cast<float>(result.spallCount),
                       result.spallVelocity_mps,
                       result.spallAngle_rad,
                       result.spallAngle_rad,
                       hi.incomingDir, FRAG_NEUTRAL_OWNER);
        }

        // 撞击气化冲量（帧末与核爆一起结算）+ 沉积热（进块级温度）
        float iAcc = result.plasmaImpulse_Ns * (result.penetrated ? 0.1f : 0.5f);
        hi.armor->AddNukeImpulse(hi.plateIndex, iAcc, result.heat_J,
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
