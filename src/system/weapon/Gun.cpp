#include "Gun.h"
#include "core/Constants.h"   // Const::PI / Const::TWO_PI
#include "../../entities/Bullet.h"
#include <cmath>
#include <algorithm>
#include <random>

namespace {
// 规范化到 (-π, π]
inline float normalizeAngle(float a) {
    while (a >  Const::PI) a -= Const::TWO_PI;
    while (a < -Const::PI) a += Const::TWO_PI;
    return a;
}
}  // namespace

Gun::Gun(float cd, int owner)
    : cooldown(cd), ownerType(owner)
{
    if (cooldown < 0.001f) cooldown = 0.001f;
}

Gun::Gun(float cd, int owner,
         const std::vector<AmmoSlot>& slots)
    : cooldown(cd), ownerType(owner)
{
    if (cooldown < 0.001f) cooldown = 0.001f;
    for (const auto& s : slots)
        addAmmoSlot(s.ammo, s.capacity);
}

const AmmoType* Gun::getAmmoTypePtr() const {
    if (m_currentSlot < 0 || m_currentSlot >= static_cast<int>(m_slots.size()))
        return nullptr;
    if (!m_slots[m_currentSlot].isAlive) return nullptr;
    return &m_slots[m_currentSlot].ammoType;
}

float Gun::getBulletSpeed() const {
    auto* ammo = getAmmoTypePtr();
    return ammo ? ammo->bulletSpeed : 1000.f;
}

bool Gun::tryFire(float dt,
                   sf::Vector2f hostPos, sf::Vector2f hostVel,
                   sf::Vector2f aimDir,
                   std::vector<Bullet>& bullets, int& bulletId,
                   float fuseTime_s) {
    timer += dt;

    if (timer < cooldown) return false;
    if (!isAlive()) return false;

    float lenSq = aimDir.x * aimDir.x + aimDir.y * aimDir.y;
    if (lenSq < 0.0001f) return false;

    auto* ammo = getAmmoTypePtr();
    if (!ammo) return false;
    int perShot = ammo->ammoPerShot;
    if (m_slots[m_currentSlot].current < perShot) return false;

    float bulletSpeed = ammo->bulletSpeed;
    sf::Color color   = ammo->color;

    // 出膛散布：两条独立正态速度误差（1σ = 比例 × 初速），平行沿 aimDir、垂直垂直于它。
    // 小角近似下 spreadPerp × bulletSpeed 直接作为垂直速度 1σ，不经过三角函数。
    sf::Vector2f bulletVel = aimDir * bulletSpeed + hostVel;
    const float spreadParallel = std::max(0.f, ammo->spreadParallel);
    const float spreadPerp     = std::max(0.f, ammo->spreadPerp);
    if (spreadParallel > 0.f || spreadPerp > 0.f) {
        static std::mt19937 rng;
        std::normal_distribution<float> distPar (0.f, spreadParallel * bulletSpeed);
        std::normal_distribution<float> distPerp(0.f, spreadPerp     * bulletSpeed);
        const sf::Vector2f perpDir(-aimDir.y, aimDir.x);   // 逆时针 90°
        bulletVel += aimDir * distPar(rng) + perpDir * distPerp(rng);
    }

    // 炮口 = 挂架点 + 瞄准偏移 = 炮管长度 (弹丸从炮口尖端出膛, 与视觉一致)
    sf::Vector2f mount = m_module.bound() ? m_module.center() : hostPos;
    sf::Vector2f muzzlePos = mount + aimDir * m_barrel.length_m;

    const WarheadDef* wh = ammo->warhead();
    // 核炮弹走碰炸：丢弃调用方装订的定时值，只由命中碰撞层引爆。
    const float shellFuseTime = (wh && wh->kind != WarheadDef::Kind::Nuclear)
        ? fuseTime_s : 0.f;
    bullets.emplace_back(muzzlePos, bulletVel, bulletId++,
                         ammo->projMaterial, ammo->projRadius_m, ammo->projLength_m,
                         ownerType, color, 6.f,
                         wh,
                         wh ? wh->burstHeight_m : 0.f,
                         shellFuseTime);

    m_slots[m_currentSlot].current -= perShot;
    timer = 0.f;
    return true;
}

// ============================================================
// 炮塔步进：把炮管世界指向转向目标，受转速与射界约束
// ============================================================
// 射界用扫过坐标表示：以 arcStart 为 0、顺时针增大，可用弧总跨度 S = sweep(arcEnd)。
// 目标在弧内就取 sweep(目标) 为期望值，否则取最近边界；在当前值与期望值之间限速移动，
// 结果始终落在 [0,S]。炮口指向与目标误差 ≤ tolRad 时判定对准。
float Gun::arcSweep(float ang) const {
    const float aStart = m_barrel.arcStart_deg * (Const::PI / 180.f);
    float p = std::fmod(ang - aStart, Const::TWO_PI);
    if (p < 0.f) p += Const::TWO_PI;
    return p;                          // [0, 2π)
}
float Gun::arcSpan() const {
    return arcSweep(m_barrel.arcEnd_deg * (Const::PI / 180.f));
}

bool Gun::targetInArc(float shipWorldAngleRad, float targetWorldAngleRad,
                      float marginRad) const {
    const float mountRad = m_barrel.mountRotation_deg * (Const::PI / 180.f);
    const float facingWorld = shipWorldAngleRad + mountRad;
    const float cT = arcSweep(normalizeAngle(targetWorldAngleRad - facingWorld));
    return cT <= arcSpan() + marginRad;
}

bool Gun::trackTurret(float dt, float shipWorldAngleRad, float targetWorldAngleRad,
                      float tolRad) {
    const float DEG    = Const::PI / 180.f;

    const float mountRad = m_barrel.mountRotation_deg * DEG;

    // 扫过坐标: start→0, 顺时针(+)为增大方向
    const float S = arcSpan();             // 可用弧总跨度 ∈ (0, 2π)

    // 当前 bearing 夹进可用弧 (保险: 初始 localBearing=0 可能落在禁区外)
    float cCur = std::max(0.f, std::min(S, arcSweep(m_localBearing)));

    // 目标相对炮台朝向的局部角 (每帧重算 facingWorld → 各向异性显式建模)
    const float facingWorld = shipWorldAngleRad + mountRad;
    const float tLocal      = normalizeAngle(targetWorldAngleRad - facingWorld);
    const float cT = arcSweep(tLocal);

    // 期望扫过坐标: 可达 → 对准目标; 不可达 → 最近边界
    float cDes;
    if (cT <= S + 1e-4f) {
        cDes = cT;
    } else {
        const float toEnd   = cT - S;       // 顺转到 end 的距离
        const float toStart = Const::TWO_PI - cT;  // 绕回 start 的距离
        cDes = (toEnd < toStart) ? S : 0.f;
    }

    // 单调移动 (扫过坐标空间, 两端 ∈ [0,S] → 不越界, 合法路径由构造保证)
    const float maxStep = m_barrel.rotSpeed_dps * DEG * dt;   // rotSpeed=0 → 0, 固定炮
    const float delta   = cDes - cCur;
    cCur += std::max(-maxStep, std::min(maxStep, delta));
    cCur  = std::max(0.f, std::min(S, cCur));

    // 存回 bearing (反解: sweep(t)=(t−aStart) mod 2π → t = aStart + p)
    m_localBearing = m_barrel.arcStart_deg * (Const::PI / 180.f) + cCur;

    // 对准判定 (barrel 世界指向 vs 目标)
    const float barrelWorld = facingWorld + m_localBearing;
    const float err = normalizeAngle(targetWorldAngleRad - barrelWorld);
    m_aligned = (std::fabs(err) <= tolRad);
    return m_aligned;
}
