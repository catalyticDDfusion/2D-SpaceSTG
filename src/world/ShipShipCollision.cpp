#include "ShipShipCollision.h"
#include "../core/Body.h"
#include "../core/Constants.h"    // Const::PI（deg→rad）
#include "../system/armor/ArmorSystem.h"
#include "../system/armor/ArmorCollision.h"  // LineSegmentIntersect / HitResult
#include <SFML/System/Vector2.hpp>
#include <cmath>
#include <utility>
#include <vector>

namespace {

// 线段-线段求交（两个有限段）。复用 Cramer 法则 LineSegmentIntersect：第一次调用确保
// u∈[0,1]（在 b 段上），再校验 r.time∈[0,1]（在 a 段上）→ 双段都命中。平行/共线 → 不命中。
bool SegmentIntersect(sf::Vector2f a1, sf::Vector2f a2,
                      sf::Vector2f b1, sf::Vector2f b2, sf::Vector2f& outPoint) {
    HitResult r = LineSegmentIntersect(a1, a2 - a1, b1, b2);
    if (r.hit && r.time >= 0.f && r.time <= 1.f) {
        outPoint = r.localPoint;
        return true;
    }
    return false;
}

}  // namespace

void resolveShipShipCollisions(const std::vector<Body*>& bodies, float dt,
                               bool playerInvincible) {
    (void)dt;

    // ── ContactManifold：Pass 1 只读构建的接触数据 ──
    struct Manifold {
        Body* a = nullptr;
        Body* b = nullptr;
        sf::Vector2f contact;      // 全部接触点质心（世界坐标）
        sf::Vector2f normal;       // 反冲法线（沿 -relVel，推开 a）
        float vn = 0.f;            // 接近速度（负=接近）
        std::vector<int> plateA;   // a 侧接触甲片索引（供 Pass 2 塌板）
        std::vector<int> plateB;   // b 侧接触甲片索引
    };
    std::vector<Manifold> manifolds;

    // ── Step 2: 对称检测对（O(n²) 无序对）──
    for (size_t i = 0; i < bodies.size(); ++i) {
        Body* A = bodies[i];
        ArmorSystem* aa = A->getArmorSystem();
        for (size_t j = i + 1; j < bodies.size(); ++j) {
            Body* B = bodies[j];
            ArmorSystem* ab = B->getArmorSystem();
            if (!ab) continue;

            // 阵营门：等值判断（同类不相撞）。玩家=0/敌=1/残骸=-1，int 精确区分。
            // ★ 特判：残骸(-1)之间允许碰撞 —— 残骸互撞走同一套冲量/塌板规则。
            const int ta = A->getCollisionType();
            const int tb = B->getCollisionType();
            if (ta == tb && ta != -1) continue;

            // AABB 粗筛
            if (!aa->GetAABB().findIntersection(ab->GetAABB()).has_value()) continue;

            // ── 逐对甲片求交，聚合接触点（只读，不塌板）──
            sf::Vector2f contactSum(0.f, 0.f);
            int nContacts = 0;
            Manifold mf;
            mf.a = A; mf.b = B;
            auto& pPlates = aa->GetPlates();
            auto& ePlates = ab->GetPlates();
            for (int pi = 0; pi < static_cast<int>(pPlates.size()); ++pi) {
                auto& pp = pPlates[pi];
                if (pp.IsDestroyed() || pp.collisionHealth <= 0) continue;
                sf::Vector2f pa1 = aa->LocalToWorld(pp.localA);
                sf::Vector2f pa2 = aa->LocalToWorld(pp.localB);
                for (int pj = 0; pj < static_cast<int>(ePlates.size()); ++pj) {
                    auto& ep = ePlates[pj];
                    if (ep.IsDestroyed() || ep.collisionHealth <= 0) continue;
                    sf::Vector2f eb1 = ab->LocalToWorld(ep.localA);
                    sf::Vector2f eb2 = ab->LocalToWorld(ep.localB);
                    sf::Vector2f contact;
                    if (!SegmentIntersect(pa1, pa2, eb1, eb2, contact)) continue;
                    contactSum += contact;
                    ++nContacts;
                    mf.plateA.push_back(pi);
                    mf.plateB.push_back(pj);
                }
            }
            if (nContacts == 0) continue;

            mf.contact = contactSum / static_cast<float>(nContacts);

            // 接触点相对速度：v_p = v_cm + ω×(p−cm)。反作用力必须用【接触点】速度，
            // 只取质心平动会漏掉自转贡献（自转相切/自转顶撞时力为 0 或方向错）。
            auto vAt = [](Body* o, sf::Vector2f p) {
                const float w = o->getAngularVelocity() * (Const::PI / 180.f);  // deg/s → rad/s
                sf::Vector2f r = p - o->getPosition();
                return o->getVelocity() + sf::Vector2f(-w * r.y, w * r.x);
            };
            sf::Vector2f relVel = vAt(A, mf.contact) - vAt(B, mf.contact);
            // 接近门：A 相对 B 沿质心连线分离 → 跳过（否则法线反向会把两船吸到一起）
            sf::Vector2f relPos = B->getPosition() - A->getPosition();
            if (relPos.x * relVel.x + relPos.y * relVel.y <= 0.f) continue;
            float relSpeed = std::sqrt(relVel.x * relVel.x + relVel.y * relVel.y);
            if (relSpeed < 1e-3f) continue;

            mf.vn     = -relSpeed;
            mf.normal = -relVel / relSpeed;   // 反冲法线（推开 a 的方向）
            manifolds.push_back(std::move(mf));
        }
    }

    // ── Step 4: 对称冲量 + 塌板（Pass 2，只写，不删任何实体）──
    for (auto& mf : manifolds) {
        float jMag = (-mf.vn) * 4e5f;                 // ★ 简单版：J = relSpeed × 4e5（未来换严格公式）
        sf::Vector2f J = mf.normal * jMag;            // 正推 a、负推 b → 对称分离
        mf.a->applyImpulseAt( J, mf.contact);
        mf.b->applyImpulseAt(-J, mf.contact);

        // 塌板（CrumplePlate 内部已接模块摧毁判定）
        // ★ 无敌：玩家侧只吃上面的冲量，装甲韧性/塌板全免；对侧照常。
        ArmorSystem* aa = mf.a->getArmorSystem();
        ArmorSystem* ab = mf.b->getArmorSystem();
        if (!(playerInvincible && mf.a->getCollisionType() == 0)) {
            for (int pi : mf.plateA) {
                auto& pp = aa->GetPlates()[static_cast<size_t>(pi)];
                if (--pp.collisionHealth <= 0) aa->CrumplePlate(pi);
            }
        }
        if (!(playerInvincible && mf.b->getCollisionType() == 0)) {
            for (int pj : mf.plateB) {
                auto& ep = ab->GetPlates()[static_cast<size_t>(pj)];
                if (--ep.collisionHealth <= 0) ab->CrumplePlate(pj);
            }
        }
    }

    // Step 3（销毁）由调用方在本阶段末统一执行（entityCleanup::run，render 之前），不在此处 erase。
}
