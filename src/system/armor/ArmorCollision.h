#pragma once
#include <SFML/System/Vector2.hpp>
#include <vector>
#include <array>
#include <algorithm>
#include <functional>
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

    float t = (segDir.x * diff.y - segDir.y * diff.x) / det;
    float u = (lineVelocity.x * diff.y - lineVelocity.y * diff.x) / det;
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

    // ── 破片生成参数 (供 SolidImpact 消费) ──
    const Material*  projMaterial     = nullptr;
    float            projLength_m    = 0.f;
    float            projRadius_m    = 0.f;
    // ★ 口径两种（同一字段随路径漂移，历史遗留）：
    //   侵彻路径 = 相对速率 rs = |v弹 − v甲|；带弹头路径 = 绝对速率 |v弹|（未减甲板速度）。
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

    // ── 物理计算结果 (由 ProcessFrameFiltered 填入, SolidImpact 直接消费) ──
    ArmorFrag::Output fragOutput{};
};

// ============================================================
// CollisionSystem — AABB粗筛 → Cramer精确求交 → 穿透逐层判定
// ============================================================
class CollisionSystem {
public:
    // 所需接口: GetPosition, GetVelocity,
    // GetMass, IsAlive, Kill, getOwnerType
    // 只处理 filter(bullet)==true 的子弹
    template<typename BulletT>
    std::vector<HitInfo> ProcessFrameFiltered(std::vector<BulletT>& bullets,
                                               std::vector<ArmorSystem*>& armors,
                                               const std::function<bool(const BulletT&)>& filter,
                                               float dt);
};

// ============================================================
// 模板实现 (header-only)
// ============================================================
template<typename BulletT>
std::vector<HitInfo> CollisionSystem::ProcessFrameFiltered(
    std::vector<BulletT>& bullets, std::vector<ArmorSystem*>& armors,
    const std::function<bool(const BulletT&)>& filter,
    float dt)
{
    std::vector<HitInfo> results;

    for (auto& bullet : bullets) {
        if (!bullet.IsAlive() || !filter(bullet)) continue;

        // ★ 本弹的位姿与帧窗口终点只求值一次：穿透结算只改弹芯长度，不改位置/速度。
        const sf::Vector2f bp  = bullet.GetPosition();
        const sf::Vector2f fwd = bp + bullet.GetVelocity() * dt;

        // ★ Swept AABB 粗筛：与射线覆盖范围一致 [pos, pos+vel*dt]。
        //   只依赖本弹 ⇒ 提到 armor 循环外只算一次（原先每个甲目标都重算一遍）。
        const float x0 = std::min(bp.x, fwd.x) - 3.f;
        const float y0 = std::min(bp.y, fwd.y) - 3.f;
        const float x1 = std::max(bp.x, fwd.x) + 3.f;
        const float y1 = std::max(bp.y, fwd.y) + 3.f;
        const sf::FloatRect swept({x0, y0}, {x1 - x0, y1 - y0});

        struct Raw { float t; ArmorSystem* armor; int idx; sf::Vector2f lp; };
        // ★ 栈上定长缓冲：避免每颗子弹堆分配 + sort
        std::array<Raw, 16> rawBuf;
        int nRaw = 0;

        for (auto* armor : armors) {
            if (!swept.findIntersection(armor->GetAABB()).has_value()) continue;

            // ★ 帧位移参数化：lv = vel * dt，使 t ∈ [0,1] 归一化
            //    窗口 = 【本 tick 末运动学更新将要执行的那一步】：多一分会提前命中，
            //    少一分会漏检 —— 不能改。
            sf::Vector2f lp  = armor->WorldToLocal(bp);
            sf::Vector2f lp2 = armor->WorldToLocal(fwd);
            sf::Vector2f lv  = lp2 - lp;

            const auto& plates = armor->GetPlates();
            for (int i = 0; i < static_cast<int>(plates.size()); ++i) {
                if (plates[i].IsDestroyed()) continue;
                HitResult hr = LineSegmentIntersect(lp, lv,
                    plates[i].localA, plates[i].localB);
                // ★ t ∈ [0, 1] 过滤：仅保留当前帧窗口内的命中
                if (hr.hit && hr.time >= 0.f && hr.time <= 1.f && nRaw < 16)
                    rawBuf[nRaw++] = {hr.time, armor, i, hr.localPoint};
            }
        }

        if (nRaw == 0) continue;

        std::sort(rawBuf.begin(), rawBuf.begin() + nRaw,
            [](const Raw& a, const Raw& b) { return a.t < b.t; });

        // ── 带弹头的弹：只取【最早命中点】，不结算侵彻/伤害（伤害由弹头负责）──
        // ★ 碰撞核里 Kill 是“只报一次”的去重机制：本弹定金后，同 tick 后续各路
        //   命中判定读到 IsAlive()==false 自动跳过，不会重复引爆。
        if (bullet.hasWarhead()) {
            const auto& rh = rawBuf[0];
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
            // 来向（归一化）：引爆侧据此沿飞行方向反推炸高。
            // ★ 本路径的 impactSpeed_mps 是【绝对速率】(= |弹丸世界速度|，未减甲板速度)，
            //   与侵彻路径的 rs（相对速率）口径不同 —— 炮弹速度远高于舰速，差值可忽略。
            sf::Vector2f inDir = bullet.GetVelocity();
            float inLen2 = inDir.x * inDir.x + inDir.y * inDir.y;
            info.incomingDir = (inLen2 > 0.0001f)
                             ? inDir / std::sqrt(inLen2)
                             : sf::Vector2f(1.f, 0.f);
            info.impactSpeed_mps = std::sqrt(inLen2);

            bullet.Kill(info.worldPoint);   // 定格在命中点（曳光延伸到此处）
            results.push_back(info);
            continue;
        }

        // --- 逐板侵彻 (exitLength 驱动) ---
        bool killed = false;

        for (int k = 0; k < nRaw; ++k) {
            const auto& rh = rawBuf[k];
            auto& plate = rh.armor->GetPlates()[rh.idx];
            if (plate.IsDestroyed()) continue;

            sf::Vector2f rv = bullet.GetVelocity() - rh.armor->GetVelocity();
            float rs = std::sqrt(rv.x * rv.x + rv.y * rv.y);
            sf::Vector2f relDir = (rs > 1e-4f) ? rv / rs : sf::Vector2f(1.f, 0.f);

            // 甲片世界法向（(-edge.y, edge.x) 的本地→世界方向）
            const sf::Vector2f edge = plate.localB - plate.localA;
            sf::Vector2f nl(edge.y, -edge.x);
            float nlLen = std::sqrt(nl.x * nl.x + nl.y * nl.y);
            sf::Vector2f wn(1.f, 0.f);
            if (nlLen > 1e-6f) {
                nl /= nlLen;
                wn = rh.armor->LocalToWorld(nl) - rh.armor->LocalToWorld(sf::Vector2f(0.f, 0.f));
                float wl = std::sqrt(wn.x * wn.x + wn.y * wn.y);
                if (wl > 1e-6f) wn /= wl;
            }
            const float cosA = std::abs(relDir.x * wn.x + relDir.y * wn.y);

            // ── 侵彻计算 (ArmorFrag) ──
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

            auto fragResult = ArmorFrag::Compute(fi);

            // ── 完好模块吸收 ──
            //   ★ 判定在【施加本次伤害之前】：本发恰好把该模块打爆也照样吸收
            //     （吸收发生在弹丸到达那一刻）。要改成"打爆它的那发不吸收"，把本行
            //     挪到下面 DestroyModule 之后即可。
            //   只对模块甲片生效：外壳层(−1) 与无 moduleId 的导弹装甲不受影响。
            //   削的是【向内飞】的产量：锥的后向、冲塞、崩落；前向锥不动。
            const bool intactModule = (plate.moduleId >= 0)
                                   && !rh.armor->IsModuleDestroyed(plate.moduleId);
            if (intactModule) {
                const float keep = 1.f - IntactModuleAbsorbFrac();
                fragResult.coneMassBack_kg *= keep;
                fragResult.plugMass_kg     *= keep;
                fragResult.spallMass_kg    *= keep;
            }

            // 弹丸世界来向 (归一化, 用于 info/生成器；孔轴用相对方向)
            sf::Vector2f inDir = bullet.GetVelocity();
            float inLen2 = inDir.x * inDir.x + inDir.y * inDir.y;
            sf::Vector2f incomingDir = (inLen2 > 0.0001f)
                                     ? inDir / std::sqrt(inLen2)
                                     : sf::Vector2f(1.f, 0.f);

            // ── 孔/圆台/崩落侵蚀 ──
            rh.armor->ApplyImpact(rh.idx, rh.lp, relDir,
                fragResult.holeRadius_m, fragResult.holeDepthNormal_m,
                fragResult.sleeveOuterRadius_m,
                fragResult.spallRadius_m, fragResult.spallDepth_m);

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
            results.push_back(info);

            // ── 穿透判定 ──
            //   ★ 完好模块：【弹丸本体不穿透】—— 就地定格，不再处理更靠后的甲片
            //     （剩下的侵彻能力连同后效一起被模块实体吃掉）。
            if (intactModule || fragResult.projectileVaporized
                || fragResult.exitLength_m <= 0.f || fragResult.exitVelocity_mps <= 0.f) {
                // 弹丸全消耗：当场定格在命中点
                bullet.Kill(info.worldPoint);
                killed = true;
                break;
            }

            // 换算回弹丸材料长度
            float newLen = fragResult.exitLength_m * plate.material->density
                         / bullet.GetDensity();
            if (newLen >= bullet.GetLength()) {
                // 打到已毁的孔 (或板太薄无消耗), 继续飞行
                continue;
            }

            bullet.ApplyPenetration(fragResult.exitLength_m, plate.material->density,
                                    fragResult.exitVelocity_mps);
        }
        // 全部命中处理完仍未死 → 命中点取最后一个 worldPoint
        if (!killed && !results.empty()) {
            bullet.Kill(results.back().worldPoint);
        }
    }
    return results;
}
