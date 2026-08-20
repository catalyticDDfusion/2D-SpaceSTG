#include "Gun.h"
#include "../../entities/Bullet.h"
#include <cmath>
#include <algorithm>

namespace {
// 规范化到 (-π, π]
inline float normalizeAngle(float a) {
    const float PI = 3.14159265f;
    const float TWO_PI = 6.28318530f;
    while (a >  PI) a -= TWO_PI;
    while (a < -PI) a += TWO_PI;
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
                   std::vector<Bullet>& bullets, int& bulletId) {
    timer += dt;

    if (timer < cooldown) return false;
    if (!isAlive()) return false;   // 绑定模块后含模块摧毁检查

    float lenSq = aimDir.x * aimDir.x + aimDir.y * aimDir.y;
    if (lenSq < 0.0001f) return false;

    // 检查当前槽位弹药
    auto* ammo = getAmmoTypePtr();
    if (!ammo) return false;
    int perShot = ammo->ammoPerShot;
    if (m_slots[m_currentSlot].current < perShot) return false;

    float bulletSpeed = ammo->bulletSpeed;
    sf::Color color   = ammo->color;

    sf::Vector2f bulletVel = aimDir * bulletSpeed + hostVel;

    // 炮口 = 挂架点 + 瞄准偏移 = 炮管长度 (弹丸从炮口尖端出膛, 与视觉一致)
    sf::Vector2f mount = m_module.bound() ? m_module.center() : hostPos;
    sf::Vector2f muzzlePos = mount + aimDir * m_barrel.length_m;
    float shotAngle = std::atan2(aimDir.y, aimDir.x) * 180.f / 3.14159265f + 90.f;

    bullets.emplace_back(muzzlePos, bulletVel, bulletId++,
                         ammo->projMaterial, ammo->projRadius_m, ammo->projLength_m,
                         ownerType, color, shotAngle, 6.f, ammo->tracerWidth);

    m_slots[m_currentSlot].current -= perShot;
    timer = 0.f;
    return true;
}

// ============================================================
// 炮塔步进：把炮管世界指向转目标, 受旋转速度 + 射界约束
// ============================================================
// barrelWorld = shipWorldAngle + mountRotation + localBearing
// 射界语义: 从 arcStart 顺时针扫到 arcEnd 的区域 = 可用区 (不再 swap/猜方向)。
//   扫过坐标 sweep(t) = (t − aStart) mod 2π ∈ [0,2π), 顺时针 = 增大方向;
//   可用弧总跨度 S = sweep(aEnd) ∈ (0,2π)。
//   可达 ⇔ sweep(目标) ≤ S。任意 start/end、>180°、跨 wrap 均正确。
// 各向异性(射界随船头转)由每帧重算 facingWorld 显式建模:
//   目标局部角 tLocal = target − facingWorld, 可达性据此判定。
// 移动: 在扫过坐标空间单调移向 cDes, 两端都在 [0,S] → 永不越界。
//   可达 → cDes = sweep(目标); 不可达 → 按顺转距离选最近边界。
// 门控: 炮口指向与目标误差 ≤ ±15° 即允许开火 (沿炮口实际指向, 与视觉一致)。
//   "乱晃鼠标不会突然停火": ±15° 扇形内持续开火, 无需死等 1° 对准。
// ============================================================
bool Gun::trackTurret(float dt, float shipWorldAngleRad, float targetWorldAngleRad) {
    const float TWO_PI = 6.28318530f;
    const float DEG    = 3.14159265f / 180.f;
    const float TOLERANCE_RAD = 15.f * DEG;   // 门控容差 ±15°

    const float mountRad = m_barrel.mountRotation_deg * DEG;
    const float aStart = m_barrel.arcStart_deg * DEG;
    const float aEnd   = m_barrel.arcEnd_deg   * DEG;

    // 扫过坐标: start→0, 顺时针(+)为增大方向
    auto sweep = [&](float ang) {
        float p = std::fmod(ang - aStart, TWO_PI);
        if (p < 0.f) p += TWO_PI;
        return p;                          // [0, 2π)
    };
    const float S = sweep(aEnd);           // 可用弧总跨度 ∈ (0, 2π)

    // 当前 bearing 夹进可用弧 (保险: 初始 localBearing=0 可能落在禁区外)
    float cCur = std::max(0.f, std::min(S, sweep(m_localBearing)));

    // 目标相对炮台朝向的局部角 (每帧重算 facingWorld → 各向异性显式建模)
    const float facingWorld = shipWorldAngleRad + mountRad;
    const float tLocal      = normalizeAngle(targetWorldAngleRad - facingWorld);
    const float cT = sweep(tLocal);

    // 期望扫过坐标: 可达 → 对准目标; 不可达 → 最近边界
    float cDes;
    if (cT <= S + 1e-4f) {
        cDes = cT;
    } else {
        const float toEnd   = cT - S;       // 顺转到 end 的距离
        const float toStart = TWO_PI - cT;  // 绕回 start 的距离
        cDes = (toEnd < toStart) ? S : 0.f;
    }

    // 单调移动 (扫过坐标空间, 两端 ∈ [0,S] → 不越界, 合法路径由构造保证)
    const float maxStep = m_barrel.rotSpeed_dps * DEG * dt;   // rotSpeed=0 → 0, 固定炮
    const float delta   = cDes - cCur;
    cCur += std::max(-maxStep, std::min(maxStep, delta));
    cCur  = std::max(0.f, std::min(S, cCur));   // 数值保险

    // 存回 bearing (反解: sweep(t)=(t−aStart) mod 2π → t = aStart + p)
    m_localBearing = aStart + cCur;

    // 对准判定 (barrel 世界指向 vs 目标)
    const float barrelWorld = facingWorld + m_localBearing;
    const float err = normalizeAngle(targetWorldAngleRad - barrelWorld);
    m_aligned = (std::fabs(err) <= TOLERANCE_RAD);
    return m_aligned;
}
