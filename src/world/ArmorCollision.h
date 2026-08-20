#pragma once
#include <SFML/System/Vector2.hpp>
#include <vector>
#include <array>
#include <algorithm>
#include <functional>
#include "../system/armor/ArmorSystem.h"
#include "../system/armor/ArmorFragmentation.h"

// ============================================================
// Cramer 法则直线-线段求交 (inline, 来自 TortchDrive)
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

    // ── 破片生成参数 (供 PlayingState 消费) ──
    const Material*  projMaterial     = nullptr;
    float            projLength_m    = 0.f;
    float            projRadius_m    = 0.f;
    float            impactSpeed_mps = 0.f;
    const Material*  plateMaterial   = nullptr;
    float            plateThickness_m = 0.f;
    int              ownerType       = -1;
    sf::Vector2f     incomingDir;           // 弹丸飞行方向 (世界坐标, 单位向量)

    // ── 物理计算结果 (由 ProcessFrameFiltered 填入, PlayingState 直接消费) ──
    ArmorFrag::Output fragOutput{};
};

// ============================================================
// CollisionSystem — AABB粗筛 → Cramer精确求交 → 穿透逐层判定
// ============================================================
class CollisionSystem {
public:
    // 所需接口: GetPosition, GetVelocity,
    // GetMass, IsAlive, Kill, GetAABB, getOwnerType
    template<typename BulletT>
    std::vector<HitInfo> ProcessFrame(std::vector<BulletT>& bullets,
                                       std::vector<ArmorSystem*>& armors,
                                       float dt);

    // 带过滤器的版本：只处理 filter(bullet)==true 的子弹
    template<typename BulletT>
    std::vector<HitInfo> ProcessFrameFiltered(std::vector<BulletT>& bullets,
                                               std::vector<ArmorSystem*>& armors,
                                               const std::function<bool(const BulletT&)>& filter,
                                               float dt);
};

// ============================================================
// 模板实现 (header-only, 和 TortchDrive 逻辑一致)
// ============================================================
template<typename BulletT>
std::vector<HitInfo> CollisionSystem::ProcessFrame(
    std::vector<BulletT>& bullets, std::vector<ArmorSystem*>& armors,
    float dt)
{
    return ProcessFrameFiltered(bullets, armors,
        [](const BulletT&) { return true; }, dt);
}

template<typename BulletT>
std::vector<HitInfo> CollisionSystem::ProcessFrameFiltered(
    std::vector<BulletT>& bullets, std::vector<ArmorSystem*>& armors,
    const std::function<bool(const BulletT&)>& filter,
    float dt)
{
    std::vector<HitInfo> results;

    for (auto& bullet : bullets) {
        if (!bullet.IsAlive() || !filter(bullet)) continue;

        struct Raw { float t; ArmorSystem* armor; int idx; sf::Vector2f lp; };
        // ★ 栈上定长缓冲：避免每颗子弹堆分配 + sort
        std::array<Raw, 16> rawBuf;
        int nRaw = 0;

        for (auto* armor : armors) {
            // ★ Swept AABB 粗筛：与射线覆盖范围一致 [pos, pos+vel*2*dt]
            {
                sf::Vector2f bp  = bullet.GetPosition();
                sf::Vector2f fwd = bp + bullet.GetVelocity() * 2.f * dt;
                float x0 = std::min(bp.x, fwd.x) - 3.f;
                float y0 = std::min(bp.y, fwd.y) - 3.f;
                float x1 = std::max(bp.x, fwd.x) + 3.f;
                float y1 = std::max(bp.y, fwd.y) + 3.f;
                sf::FloatRect swept({x0, y0}, {x1 - x0, y1 - y0});
                auto opt = swept.findIntersection(armor->GetAABB());
                if (!opt.has_value()) continue;
            }

            // ★ 帧位移参数化：lv = vel * 2*dt，使 t ∈ [0,1] 归一化
            //    2*dt 提供帧率波动安全余量，时间误差可忽略
            sf::Vector2f lp  = armor->WorldToLocal(bullet.GetPosition());
            sf::Vector2f lp2 = armor->WorldToLocal(
                bullet.GetPosition() + bullet.GetVelocity() * 2.f * dt);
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

        // --- 逐板侵彻 (exitLength 驱动) ---
        bool killed = false;

        for (int k = 0; k < nRaw; ++k) {
            const auto& rh = rawBuf[k];
            auto& plate = rh.armor->GetPlates()[rh.idx];
            if (plate.IsDestroyed()) continue;

            sf::Vector2f rv = bullet.GetVelocity() - rh.armor->GetVelocity();
            float rs = std::sqrt(rv.x * rv.x + rv.y * rv.y);

            // ── 侵彻计算 (ArmorFrag) ──
            ArmorFrag::Input fi;
            fi.projMass_kg      = bullet.GetMass();
            fi.projDensity_kgpm3 = bullet.GetDensity();
            fi.projLength_m     = bullet.GetLength();
            fi.projRadius_m     = bullet.GetRadius();
            fi.impactSpeed_mps  = rs;
            fi.plateThickness_m = plate.GetBlockThicknessAt(rh.lp);
            if (fi.plateThickness_m <= 0.f) continue;  // 甲块已毁 → 穿弹
            fi.material          = plate.material;

            auto fragResult = ArmorFrag::Compute(fi);

            // 弹丸世界来向 (归一化, 用于入口/出口面判定)
            sf::Vector2f inDir = bullet.GetVelocity();
            float inLen2 = inDir.x * inDir.x + inDir.y * inDir.y;
            sf::Vector2f incomingDir = (inLen2 > 0.0001f)
                                     ? inDir / std::sqrt(inLen2)
                                     : sf::Vector2f(1.f, 0.f);

            // ── 弹丸命中: 按来向分入口/出口面, 入口挖坑 + 出口崩落 ──
            rh.armor->ApplyImpact(rh.idx, rh.lp, incomingDir,
                fragResult.craterRadius_m, fragResult.craterDepth_m,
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
            info.fragOutput = fragResult;

            if (plate.moduleId >= 0 && rh.armor->IsPlateFatalToModule(rh.idx)) {
                rh.armor->DestroyModule(plate.moduleId);
                info.moduleDestroyed = true;
            }
            results.push_back(info);

            // ── 穿透判定 ──
            if (fragResult.exitLength_m <= 0.f) {
                // 弹丸全消耗
                bullet.SetDeathPos(info.worldPoint);
                bullet.Kill();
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

            bullet.ApplyPenetration(fragResult.exitLength_m, plate.material->density);
        }
        // 全部命中处理完仍未死 → 命中点取最后一个 worldPoint
        if (!killed && !results.empty()) {
            bullet.SetDeathPos(results.back().worldPoint);
            bullet.Kill();
        }
    }
    return results;
}
