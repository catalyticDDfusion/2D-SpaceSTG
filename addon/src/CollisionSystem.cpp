#include "CollisionSystem.h"

std::vector<HitInfo> CollisionSystem::ProcessFrame(
    std::vector<Bullet>&  bullets,
    std::vector<Armor*>&  armors)
{
    std::vector<HitInfo> results;

    for (auto& bullet : bullets)
    {
        if (!bullet.IsAlive())
            continue;

        // ============================================================
        //  第一 + 第二阶段：AABB 粗筛 → 精确求交（收集所有命中）
        // ============================================================
        struct RawHit
        {
            float        t;
            Armor*       armor;
            int          plateIdx;
            sf::Vector2f localPoint;
        };
        std::vector<RawHit> rawHits;

        for (auto* armor : armors)
        {
            // ---- AABB 粗筛 ----
            sf::FloatRect bulletAABB = bullet.GetAABB();
            auto optIntersection = bulletAABB.findIntersection(armor->GetAABB());
            if (!optIntersection.has_value())
                continue;

            // ---- 精确求交：子弹轨迹 P(t)=localPos + t*localVel ----
            sf::Vector2f localPos  = armor->WorldToLocal(bullet.GetPosition());
            sf::Vector2f localPos2 = armor->WorldToLocal(
                bullet.GetPosition() + bullet.GetVelocity());
            sf::Vector2f localVel  = localPos2 - localPos;

            const auto& plates = armor->GetPlates();
            for (int i = 0; i < static_cast<int>(plates.size()); ++i)
            {
                if (plates[i].IsDestroyed())
                    continue;

                HitResult hr = LineSegmentIntersect(
                    localPos, localVel,
                    plates[i].localA, plates[i].localB);

                if (hr.hit)
                    rawHits.push_back({hr.time, armor, i, hr.localPoint});
            }
        }

        if (rawHits.empty())
            continue;

        // ============================================================
        //  按命中时间 t 升序排列
        // ============================================================
        std::sort(rawHits.begin(), rawHits.end(),
            [](const RawHit& a, const RawHit& b) { return a.t < b.t; });

        // ============================================================
        //  穿透逐层判定
        // ============================================================
        int  remainingPen = bullet.GetPenetrationLevel();
        bool dealtDamage   = false;   // 是否造成过伤害（用于事后销毁）

        for (const auto& rh : rawHits)
        {
            auto& plate = rh.armor->GetPlates()[rh.plateIdx];

            // 重新检查：可能被前面命中的模块销毁波及
            if (plate.IsDestroyed())
                continue;

            // --- 穿甲判定 ---
            remainingPen -= plate.armorLevel;

            // --- 造成伤害 ---
            plate.ApplyDamage(bullet.GetDamage());
            dealtDamage = true;

            // --- 构建 HitInfo ---
            HitInfo info;
            info.armor                = rh.armor;
            info.plateIndex           = rh.plateIdx;
            info.moduleId             = plate.moduleId;
            info.moduleDestroyed      = false;
            info.localPoint           = rh.localPoint;
            info.worldPoint           = rh.armor->LocalToWorld(rh.localPoint);
            info.hitTime              = rh.t;
            info.remainingPenetration = remainingPen;
            info.bullet               = &bullet;

            // --- 模块销毁检测 ---
            if (plate.moduleId >= 0 && plate.IsDestroyed())
            {
                rh.armor->DestroyModule(plate.moduleId);
                info.moduleDestroyed = true;

                auto* def = rh.armor->GetModuleDef(plate.moduleId);
                std::cout << "[MODULE DESTROYED] "
                          << (def ? def->name : "Unknown")
                          << " (ID=" << plate.moduleId << ")" << std::endl;
            }

            results.push_back(info);

            // --- 调试输出 ---
            std::cout << "[HIT] "
                      << ((plate.moduleId >= 0) ? "MOD" : "HULL")
                      << " p=" << rh.plateIdx
                      << " | t=" << rh.t << "s"
                      << " | penR=" << remainingPen
                      << " | hp=" << plate.hp << "/" << plate.maxHp
                      << " | loc=(" << rh.localPoint.x << "," << rh.localPoint.y << ")"
                      << std::endl;

            // --- 穿甲耗尽 → 子弹停止 ---
            if (remainingPen <= 0)
            {
                bullet.Kill();
                break;
            }
        }

        // 穿透后仍有剩余能力：子弹已穿过装甲，销毁防止下一帧重复命中
        if (dealtDamage && bullet.IsAlive())
            bullet.Kill();
    }

    return results;
}
