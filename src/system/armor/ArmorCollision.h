#pragma once
#include <SFML/System/Vector2.hpp>
#include <vector>
#include <array>
#include <cstddef>
#include <algorithm>
#include <chrono>
#include "ArmorSystem.h"
#include "ArmorFragmentation.h"
#include "../../contract/WarheadDef.h"   // WarheadDef（带弹头的弹丸：命中即引爆）

// ============================================================
// Cramer 法则直线-线段求交 (inline)
// ============================================================
struct HitResult {
    bool         hit = false;
    sf::Vector2f localPoint;
    float        time = 0.f;   // t < 0 = 过去命中(离散穿越)
};

inline HitResult LineSegmentIntersect(
    sf::Vector2f lineOrigin, sf::Vector2f lineVelocity,
    sf::Vector2f segA, sf::Vector2f segB)
{
    HitResult r;
    sf::Vector2f segDir = segB - segA;
    sf::Vector2f diff   = segA - lineOrigin;
    float det = segDir.x * lineVelocity.y - segDir.y * lineVelocity.x;
    if (std::abs(det) < 1e-6f) return r;  // 平行

    const float invDet = 1.f / det;
    float t = (segDir.x * diff.y - segDir.y * diff.x) * invDet;
    float u = (lineVelocity.x * diff.y - lineVelocity.y * diff.x) * invDet;
    if (u >= 0.f && u <= 1.f) {
        r.hit        = true;
        r.localPoint = segA + u * segDir;
        r.time       = t;
    }
    return r;
}

// ============================================================
// HitInfo — 碰撞命中记录
// ============================================================
struct HitInfo {
    ArmorSystem* armor           = nullptr;
    int          plateIndex      = -1;
    int          moduleId        = -1;
    bool         moduleDestroyed = false;
    sf::Vector2f localPoint, worldPoint;
    float        hitTime             = 0.f;

    const Material*  projMaterial     = nullptr;
    float            projLength_m    = 0.f;
    float            projRadius_m    = 0.f;
    float            impactSpeed_mps = 0.f;
    const Material*  plateMaterial   = nullptr;
    float            plateThickness_m = 0.f;
    int              ownerType       = -1;
    sf::Vector2f     incomingDir;           // 弹丸飞行方向 (世界坐标单位向量；两路径都取【绝对】速度方向)
    sf::Vector2f     relativeDir;           // 相对速度方向（侵彻路径专用；孔轴/前后向用它）

    // ── 带弹头的弹丸：只取命中点、不结算伤害（侵彻/frag 全跳过）──
    // 非空 = 本命中由引信层消费：爆点 = worldPoint − incomingDir × burstHeight_m。
    const WarheadDef* warhead      = nullptr;
    float             burstHeight_m = 0.f;    // 炸高 (m)，0 = 碰炸

    ArmorFrag::Output fragOutput{};
};

// 碰撞内部分段计时（仅诊断；nullptr = 不计时）。
struct CollisionProfile {
    float calcMs  = 0.f;   // ArmorFrag::Compute
    float applyMs = 0.f;   // ArmorSystem::ApplyImpact
};

// ============================================================
// CollisionSystem — AABB粗筛 → Cramer精确求交 → 穿透逐层判定
// ============================================================
class CollisionSystem {
public:
    // begin: 只测 [begin, size)。破片级联用 —— 前几轮破片本帧位姿不变、甲片只更破，
    //        重测必零命中；与全扫等价，RNG 顺序不变。
    template<typename BulletT, typename Pred>
    void ProcessFrameFiltered(std::vector<BulletT>& bullets,
                              const std::vector<ArmorSystem*>& armors,
                              Pred&& filter, float dt,
                              std::vector<HitInfo>& out,
                              std::size_t begin = 0,
                              CollisionProfile* timing = nullptr);
};

template<typename BulletT, typename Pred>
void CollisionSystem::ProcessFrameFiltered(
    std::vector<BulletT>& bullets, const std::vector<ArmorSystem*>& armors,
    Pred&& filter, float dt, std::vector<HitInfo>& out, std::size_t begin,
    CollisionProfile* timing)
{
    if (armors.empty() || begin >= bullets.size()) return;

    struct Box { float l, t, r, b; ArmorSystem* armor; };
    std::vector<Box> armorBoxes;
    armorBoxes.reserve(armors.size());
    for (auto* armor : armors) {
        const sf::FloatRect ab = armor->GetAABB();
        if (ab.size.x <= 0.f || ab.size.y <= 0.f) continue;
        armorBoxes.push_back({ab.position.x, ab.position.y,
                              ab.position.x + ab.size.x, ab.position.y + ab.size.y,
                              armor});
    }
    std::vector<int> plateCandidates;

    for (std::size_t bi = begin; bi < bullets.size(); ++bi) {
        auto& bullet = bullets[bi];
        if (!bullet.IsAlive() || !filter(bullet)) continue;

        // 穿透只改弹芯长度，不改位置/速度 ⇒ 本弹窗口只求值一次。
        const sf::Vector2f bp  = bullet.GetPosition();
        const sf::Vector2f fwd = bp + bullet.GetVelocity() * dt;

        const float x0 = std::min(bp.x, fwd.x) - 3.f;
        const float y0 = std::min(bp.y, fwd.y) - 3.f;
        const float x1 = std::max(bp.x, fwd.x) + 3.f;
        const float y1 = std::max(bp.y, fwd.y) + 3.f;

        struct Raw { float t; ArmorSystem* armor; int idx; sf::Vector2f lp; };
        std::array<Raw, 32> rawBuf;
        int nRaw = 0;

        for (const Box& box : armorBoxes) {
            if (x1 <= box.l || box.r <= x0 || y1 <= box.t || box.b <= y0) continue;

            ArmorSystem* armor = box.armor;

            // lv = vel*dt ⇒ t∈[0,1]。窗口 = 本 tick 末将执行的那一步，不能多也不能少。
            sf::Vector2f lp  = armor->WorldToLocal(bp);
            sf::Vector2f lp2 = armor->WorldToLocal(fwd);
            sf::Vector2f lv  = lp2 - lp;

            const auto& plates = armor->GetPlates();
            armor->collectPlateCandidates(lp, lp2, plateCandidates);
            for (int i : plateCandidates) {
                if (plates[i].IsDestroyed()) continue;
                HitResult hr = LineSegmentIntersect(lp, lv,
                    plates[i].localA, plates[i].localB);
                if (hr.hit && hr.time >= 0.f && hr.time <= 1.f && nRaw < static_cast<int>(rawBuf.size()))
                    rawBuf[nRaw++] = {hr.time, armor, i, hr.localPoint};
            }
        }

        if (nRaw == 0) continue;

        if (bullet.hasWarhead()) {
            int best = 0;
            for (int k = 1; k < nRaw; ++k)
                if (rawBuf[k].t < rawBuf[best].t) best = k;
            const auto& rh = rawBuf[best];
            HitInfo info;
            info.armor         = rh.armor;
            info.plateIndex    = rh.idx;
            info.localPoint    = rh.lp;
            info.worldPoint    = rh.armor->LocalToWorld(rh.lp);
            info.hitTime       = rh.t;
            info.ownerType     = bullet.getOwnerType();
            info.projMaterial  = bullet.GetMaterial();
            info.projLength_m  = bullet.GetLength();
            info.projRadius_m  = bullet.GetRadius();
            info.warhead       = bullet.warhead();
            info.burstHeight_m = bullet.burstHeight();
            // 来向：引爆侧据此反推炸高。
            // impactSpeed 是绝对速率（未减甲板速度），与侵彻路径的 rs 口径不同。
            sf::Vector2f inDir = bullet.GetVelocity();
            float inLen2 = inDir.x * inDir.x + inDir.y * inDir.y;
            info.incomingDir = (inLen2 > 0.0001f)
                             ? inDir / std::sqrt(inLen2)
                             : sf::Vector2f(1.f, 0.f);
            info.impactSpeed_mps = std::sqrt(inLen2);

            bullet.Kill(info.worldPoint);
            out.push_back(info);
            continue;
        }

        for (int i = 1; i < nRaw; ++i) {
            const Raw key = rawBuf[i];
            int j = i - 1;
            while (j >= 0 && rawBuf[j].t > key.t) { rawBuf[j + 1] = rawBuf[j]; --j; }
            rawBuf[j + 1] = key;
        }

        // out 跨弹共享：定格只能用本弹自己的命中点。
        const std::size_t firstHit = out.size();
        bool killed = false;

        for (int k = 0; k < nRaw; ++k) {
            const auto& rh = rawBuf[k];
            auto& plate = rh.armor->GetPlates()[rh.idx];

            sf::Vector2f rv = bullet.GetVelocity() - rh.armor->GetVelocity();
            float rs = std::sqrt(rv.x * rv.x + rv.y * rv.y);
            sf::Vector2f relDir = (rs > 1e-4f) ? rv / rs : sf::Vector2f(1.f, 0.f);

            // nl 已按板长归一化；LocalToWorld 保长 ⇒ wn 无需再归一化。
            // plate.length 由构造时端点算好；SetModulePlatePoints 是保长旋转。
            const sf::Vector2f edge = plate.localB - plate.localA;
            sf::Vector2f wn(1.f, 0.f);
            if (plate.length > 1e-6f) {
                const sf::Vector2f nl(edge.y / plate.length, -edge.x / plate.length);
                wn = rh.armor->LocalToWorld(nl) - rh.armor->LocalToWorld(sf::Vector2f(0.f, 0.f));
            }
            const float cosA = std::abs(relDir.x * wn.x + relDir.y * wn.y);

            ArmorFrag::Input fi;
            fi.projMass_kg       = bullet.GetMass();
            fi.projDensity_kgpm3 = bullet.GetDensity();
            fi.projMaterial      = bullet.GetMaterial();
            fi.projLength_m      = bullet.GetLength();
            fi.projRadius_m      = bullet.GetRadius();
            fi.impactSpeed_mps   = rs;
            fi.plateThickness_m  = plate.GetBlockThicknessAt(rh.lp);
            if (fi.plateThickness_m <= 0.f) continue;  // 甲块已毁 → 穿弹
            fi.plateOriginalThickness_m = plate.originalThickness_m;
            fi.cosAngle          = cosA;
            fi.material          = plate.material;

            const auto tCalc0 = timing ? std::chrono::steady_clock::now()
                                       : std::chrono::steady_clock::time_point{};
            auto fragResult = ArmorFrag::Compute(fi);
            if (timing)
                timing->calcMs += std::chrono::duration<float, std::milli>(
                    std::chrono::steady_clock::now() - tCalc0).count();

            // 完好模块吸收内向后效（后向锥/冲塞/崩落）；外壳与导弹装甲不生效。
            // 判定在施加本次伤害之前 ⇒ 打爆它的那发也照样吸收。
            const bool intactModule = (plate.moduleId >= 0)
                                   && !rh.armor->IsModuleDestroyed(plate.moduleId);
            if (intactModule) {
                const float keep = 1.f - IntactModuleAbsorbFrac();
                fragResult.coneMassBack_kg *= keep;
                fragResult.plugMass_kg     *= keep;
                fragResult.spallMass_kg    *= keep;
            }

            // 世界来向（孔轴走 relDir）。
            sf::Vector2f inDir = bullet.GetVelocity();
            float inLen2 = inDir.x * inDir.x + inDir.y * inDir.y;
            sf::Vector2f incomingDir = (inLen2 > 0.0001f)
                                     ? inDir / std::sqrt(inLen2)
                                     : sf::Vector2f(1.f, 0.f);

            const auto tApply0 = timing ? std::chrono::steady_clock::now()
                                        : std::chrono::steady_clock::time_point{};
            rh.armor->ApplyImpact(rh.idx, rh.lp, relDir,
                fragResult.holeRadius_m, fragResult.holeDepthNormal_m,
                fragResult.sleeveOuterRadius_m,
                fragResult.spallRadius_m, fragResult.spallDepth_m);
            if (timing)
                timing->applyMs += std::chrono::duration<float, std::milli>(
                    std::chrono::steady_clock::now() - tApply0).count();

            HitInfo info;
            info.armor            = rh.armor;
            info.plateIndex       = rh.idx;
            info.moduleId         = plate.moduleId;
            info.moduleDestroyed  = false;
            info.localPoint       = rh.lp;
            info.worldPoint       = rh.armor->LocalToWorld(rh.lp);
            info.hitTime          = rh.t;
            info.projMaterial     = bullet.GetMaterial();
            info.projLength_m     = bullet.GetLength();
            info.projRadius_m     = bullet.GetRadius();
            info.plateMaterial    = plate.material;
            info.plateThickness_m = plate.originalThickness_m;
            info.ownerType        = bullet.getOwnerType();
            info.impactSpeed_mps  = rs;
            info.incomingDir      = incomingDir;
            info.relativeDir      = relDir;
            info.fragOutput = fragResult;

            if (plate.moduleId >= 0 && rh.armor->IsPlateFatalToModule(rh.idx)) {
                rh.armor->DestroyModule(plate.moduleId);
                info.moduleDestroyed = true;
            }
            out.push_back(info);

            // 完好模块/汽化/无残长残速 ⇒ 就地定格，不再处理更靠后的甲片。
            if (intactModule || fragResult.projectileVaporized
                || fragResult.exitLength_m <= 0.f || fragResult.exitVelocity_mps <= 0.f) {
                bullet.Kill(info.worldPoint);
                killed = true;
                break;
            }

            float newLen = fragResult.exitLength_m * plate.material->density
                         / bullet.GetDensity();
            if (newLen >= bullet.GetLength()) {
                continue;
            }

            bullet.ApplyPenetration(fragResult.exitLength_m, plate.material->density,
                                    fragResult.exitVelocity_mps);
        }
        // 命中全被跳过（打孔）时不得 Kill；也不能借用 out 里别的弹的命中点。
        if (!killed && out.size() > firstHit) {
            bullet.Kill(out.back().worldPoint);
        }
    }
}
