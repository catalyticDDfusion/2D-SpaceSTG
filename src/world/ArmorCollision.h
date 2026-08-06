#pragma once
#include <SFML/System/Vector2.hpp>
#include <vector>
#include <array>
#include <algorithm>
#include <functional>
#include "../system/armor/ArmorSystem.h"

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
    int          remainingPenetration = 0;
};

// ============================================================
// CollisionSystem — AABB粗筛 → Cramer精确求交 → 穿透逐层判定
// ============================================================
class CollisionSystem {
public:
    // 需要特定接口的 Bullet: GetPosition, GetVelocity, GetPenetrationLevel,
    // GetDamage, IsAlive, Kill, GetAABB
    template<typename BulletT>
    std::vector<HitInfo> ProcessFrame(std::vector<BulletT>& bullets,
                                       std::vector<ArmorSystem*>& armors);

    // 带过滤器的版本：只处理 filter(bullet)==true 的子弹
    template<typename BulletT>
    std::vector<HitInfo> ProcessFrameFiltered(std::vector<BulletT>& bullets,
                                               std::vector<ArmorSystem*>& armors,
                                               const std::function<bool(const BulletT&)>& filter);
};

// ============================================================
// 模板实现 (header-only, 和 TortchDrive 逻辑一致)
// ============================================================
template<typename BulletT>
std::vector<HitInfo> CollisionSystem::ProcessFrame(
    std::vector<BulletT>& bullets, std::vector<ArmorSystem*>& armors)
{
    std::vector<HitInfo> results;

    for (auto& bullet : bullets) {
        if (!bullet.IsAlive()) continue;

        // --- 收集本弹所有命中 (AABB粗筛 + 精确求交) ---
        struct Raw { float t; ArmorSystem* armor; int idx; sf::Vector2f lp; };
        // ★ 栈上定长缓冲：避免每颗子弹堆分配 + sort
        std::array<Raw, 16> rawBuf;
        int nRaw = 0;

        for (auto* armor : armors) {
            auto opt = bullet.GetAABB().findIntersection(armor->GetAABB());
            if (!opt.has_value()) continue;

            sf::Vector2f lp  = armor->WorldToLocal(bullet.GetPosition());
            sf::Vector2f lp2 = armor->WorldToLocal(
                bullet.GetPosition() + bullet.GetVelocity());
            sf::Vector2f lv  = lp2 - lp;

            const auto& plates = armor->GetPlates();
            for (int i = 0; i < static_cast<int>(plates.size()); ++i) {
                if (plates[i].IsDestroyed()) continue;
                HitResult hr = LineSegmentIntersect(lp, lv,
                    plates[i].localA, plates[i].localB);
                if (hr.hit && nRaw < 16) rawBuf[nRaw++] = {hr.time, armor, i, hr.localPoint};
            }
        }

        if (nRaw == 0) continue;

        // --- 按命中时间排序 ---
        std::sort(rawBuf.begin(), rawBuf.begin() + nRaw,
            [](const Raw& a, const Raw& b) { return a.t < b.t; });

        // --- 穿透逐层判定 ---
        int remPen = bullet.GetPenetrationLevel();
        bool dealt = false;

        for (int k = 0; k < nRaw; ++k) {
            const auto& rh = rawBuf[k];
            auto& plate = rh.armor->GetPlates()[rh.idx];
            if (plate.IsDestroyed()) continue;

            remPen -= plate.scheme->armorGrade;
            ApplyDamageToPlate(plate, bullet.GetMass(), bullet.GetVelocity(), rh.armor->GetVelocity());
            dealt = true;

            HitInfo info;
            info.armor           = rh.armor;
            info.plateIndex      = rh.idx;
            info.moduleId        = plate.moduleId;
            info.moduleDestroyed = false;
            info.localPoint      = rh.lp;
            info.worldPoint      = rh.armor->LocalToWorld(rh.lp);
            info.hitTime         = rh.t;
            info.remainingPenetration = remPen;

            if (plate.moduleId >= 0 && plate.IsDestroyed()) {
                rh.armor->DestroyModule(plate.moduleId);
                info.moduleDestroyed = true;
            }
            results.push_back(info);

            if (remPen <= 0) { bullet.Kill(); break; }
        }
        if (dealt && bullet.IsAlive()) bullet.Kill();
    }
    return results;
}

template<typename BulletT>
std::vector<HitInfo> CollisionSystem::ProcessFrameFiltered(
    std::vector<BulletT>& bullets, std::vector<ArmorSystem*>& armors,
    const std::function<bool(const BulletT&)>& filter)
{
    std::vector<HitInfo> results;

    for (auto& bullet : bullets) {
        if (!bullet.IsAlive() || !filter(bullet)) continue;

        struct Raw { float t; ArmorSystem* armor; int idx; sf::Vector2f lp; };
        // ★ 栈上定长缓冲：避免每颗子弹堆分配 + sort
        std::array<Raw, 16> rawBuf;
        int nRaw = 0;

        for (auto* armor : armors) {
            auto opt = bullet.GetAABB().findIntersection(armor->GetAABB());
            if (!opt.has_value()) continue;

            sf::Vector2f lp  = armor->WorldToLocal(bullet.GetPosition());
            sf::Vector2f lp2 = armor->WorldToLocal(
                bullet.GetPosition() + bullet.GetVelocity());
            sf::Vector2f lv  = lp2 - lp;

            const auto& plates = armor->GetPlates();
            for (int i = 0; i < static_cast<int>(plates.size()); ++i) {
                if (plates[i].IsDestroyed()) continue;
                HitResult hr = LineSegmentIntersect(lp, lv,
                    plates[i].localA, plates[i].localB);
                if (hr.hit && nRaw < 16) rawBuf[nRaw++] = {hr.time, armor, i, hr.localPoint};
            }
        }

        if (nRaw == 0) continue;

        std::sort(rawBuf.begin(), rawBuf.begin() + nRaw,
            [](const Raw& a, const Raw& b) { return a.t < b.t; });

        int remPen = bullet.GetPenetrationLevel();
        bool dealt = false;

        for (int k = 0; k < nRaw; ++k) {
            const auto& rh = rawBuf[k];
            auto& plate = rh.armor->GetPlates()[rh.idx];
            if (plate.IsDestroyed()) continue;

            remPen -= plate.scheme->armorGrade;
            ApplyDamageToPlate(plate, bullet.GetMass(), bullet.GetVelocity(), rh.armor->GetVelocity());
            dealt = true;

            HitInfo info;
            info.armor           = rh.armor;
            info.plateIndex      = rh.idx;
            info.moduleId        = plate.moduleId;
            info.moduleDestroyed = false;
            info.localPoint      = rh.lp;
            info.worldPoint      = rh.armor->LocalToWorld(rh.lp);
            info.hitTime         = rh.t;
            info.remainingPenetration = remPen;

            if (plate.moduleId >= 0 && plate.IsDestroyed()) {
                rh.armor->DestroyModule(plate.moduleId);
                info.moduleDestroyed = true;
            }
            results.push_back(info);

            if (remPen <= 0) { bullet.Kill(); break; }
        }
        if (dealt && bullet.IsAlive()) bullet.Kill();
    }
    return results;
}
