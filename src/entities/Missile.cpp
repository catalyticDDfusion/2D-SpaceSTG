#include "Missile.h"
#include "../world/effects.h"
#include "../world/AreaDamage.h"
#include "../system/weapon/warhead/NuclearWarhead.h"
#include "../world/SimpleExhaustRenderer.h"
#include "../world/ShipRenderer.h"
#include "../system/weapon/warhead/NuclearWarhead.h"
#include "../system/weapon/warhead/KineticWarhead.h"
#include <cmath>

#include "../world/Nagv.h"

namespace {
// 弹种战斗部定义 → 具体战斗部实例（自持给本导弹用）。
// ★ 原实现驻留在 ShipHardware 的"每舰战斗部池"中；现已改为导弹自造自持，
//   不再需要池/地址稳定/跨容器指针。配置(warheadDef)是唯一真源。
std::unique_ptr<Warhead> makeWarhead(const WarheadDef& w) {
    if (w.kind == WarheadDef::Kind::Nuclear)
        return std::make_unique<NuclearWarhead>(w.yield_J, w.plasmaMass_kg);
    return std::make_unique<KineticWarhead>(w.material, w.mass_kg);
}
}  // namespace

// 稳定唯一 ID 计数器
unsigned long long Missile::s_nextId = 1;

// ============================================================
// 新构造：弹种 + 发射指令
// ============================================================
Missile::Missile(sf::Vector2f pos, sf::Vector2f vel, int ownerType,
                 Body* target,
                 const MissileAmmoType& ammo, const LaunchCommand& cmd)
    : Rocket(pos, vel,
             ammo.dryMass_kg + ammo.warheadDef.runtimeMass_kg(),
             Rocket::Config{
               .maxThrust_N         = ammo.thrust_N,
               .exhaustVelocity_mps = ammo.exhaustVelocity_mps,
               .propellantMass_kg   = ammo.propellantMass_kg
             })
    , ownerType(ownerType)
    , m_warhead(makeWarhead(ammo.warheadDef))   // ★ 自造自持，随本导弹销毁
    , m_target(target)
    , m_fuze(cmd.fuze)
    , m_proxFuseDist(cmd.proxDist)
    , m_contactStandoff(cmd.contactStandoff)
    , m_aimPoint(cmd.aimPoint)
    , m_aimSource(cmd.aimSource)
    , m_isInterceptor(cmd.isInterceptor)
    , m_batchId(cmd.batchId)
    , m_bodyLength(ammo.bodyLength)
    , m_bodyWidth(ammo.bodyWidth)
    , m_id(s_nextId++)
{
    shape.setRadius(1.0f);
    shape.setOrigin(sf::Vector2f(1.f, 1.f));
    shape.setFillColor(ammo.color);
    shape.setPosition(position);

    m_prevPos = pos;
    m_navGain = 0.95f * cmd.navGain + 0.05f * (static_cast<float>(rand()) / static_cast<float>(RAND_MAX));

    // ── 装甲：等腰三角形甲片 (尺寸来自弹种配置) ──
    float hl = ammo.bodyLength * 0.5f;  // 半长
    float hw = ammo.bodyWidth  * 0.5f;  // 半宽
    m_armor.AddLayer(ammo.bodyScheme, ammo.bodyThickness);
    m_armor.AddHullPlate(0, { 0.f, -hl }, {-hw, hl});   // 左刃
    m_armor.AddHullPlate(0, {-hw, hl}, { hw, hl});       // 后底
    m_armor.AddHullPlate(0, { hw, hl}, { 0.f, -hl});     // 右刃
    m_armor.SetPosition(position);
    m_armor.SetVelocity(velocity);
}

// ============================================================
// 更新
// ============================================================
void Missile::update(float deltaTime) {
    // 已引爆/已毁：不再推进（粒子已由 detonate/destroy 立即发出，独立存活，与此帧无关）
    if (m_destroyed) return;
    m_prevPos = position;
    sf::Vector2f targetPos(0.f, 0.f);
    sf::Vector2f targetVel(0.f, 0.f);
    bool hasTarget = false;

    if (m_target && !m_target->isDead()) {
        targetPos = m_target->getPosition();
        targetVel = m_target->getVelocity();
        hasTarget = true;
    }

    if (getPropellantMass() > 0.f) {
        sf::Vector2f thrustDir(0.f, 0.f);

        if (hasTarget) {
            thrustDir = missileAi(position, velocity, targetPos, targetVel, m_navGain);
        } else {
            // ★ 驾束制导：每帧从动态源读取当前鼠标位置
            if (m_aimSource)
                m_aimPoint = *m_aimSource;
            if (m_aimPoint.x != 0.f || m_aimPoint.y != 0.f)
                thrustDir = mouseChase(position, m_aimPoint);
        }

        float dirLen2 = thrustDir.x * thrustDir.x + thrustDir.y * thrustDir.y;
        if (dirLen2 > 0.0001f) {
            auto result = thrust(deltaTime, 1.0f, thrustDir);
            // ★ 指向 = 制导方向：鼻尖沿轴向（=推力方向），导航参数决定鼻尖朝哪
            angle = std::atan2(thrustDir.y, thrustDir.x) * 180.f / 3.1415926535f;

            if (result.active && m_exhaust) {
                sf::Vector2f dir = thrustDir / std::sqrt(dirLen2);
                SimpleExhaustState es;
                es.nozzlePos    = position - dir * 1.5f;
                es.direction    = -dir;
                es.length       = 3.f + 8.f * (result.thrustForce_N / getMaxThrust());
                es.halfAngleDeg = 60.f;
                es.opacity      = 0.8f;
                es.color        = (ownerType == 0) ? sf::Color::Yellow : sf::Color(255, 100, 80);
                es.active       = true;
                m_exhaust->submit(es);
            }
        }
    }

    if (getPropellantMass() <= 0.f) {
        selfDestructTimer += deltaTime;
    }

    // ── 拦截弹：目标已死 → 自毁倒计时 ──
    if (m_targetDied) {
        m_noTargetTimer += deltaTime;
        if (m_noTargetTimer > 3.f)
            m_destroyed = true;  // 目标死后 3s 自毁
    }

    // ── 拦截弹飞越目标判定 ──
    if (hasTarget && m_isInterceptor) {
        sf::Vector2f toTarget = targetPos - position;
        sf::Vector2f relVel   = velocity - targetVel;
        float dot = toTarget.x * relVel.x + toTarget.y * relVel.y;
        if (dot < 5.f) {  // 不再接近目标 → 废了
            m_wastedTimer += deltaTime;
            if (m_wastedTimer > 3.f)
                m_destroyed = true;  // 飞越目标，直接消失
        } else {
            m_wastedTimer = 0.f;
        }
    }

    // ── 导弹指向 ──
    // 鼻尖只由制导方向(推力方向)驱动。无推进(滑翔)时保持上一帧指向(angle 为持久成员，
    // 本帧不改自然保留上次值)。不沿世界/以太速度矢量——绝对速度与机体朝向无关，做兜底无意义。

    Rocket::update(deltaTime);
    shape.setPosition(position);
    m_armor.SetPosition(position);
    m_armor.SetVelocity(velocity);
    m_armor.SetRotation(angle+90.f);
}

void Missile::draw(sf::RenderWindow& window) const {
    if (ShipRenderer::isWireframe()) m_armor.Draw(window);
    else ShipRenderer::draw(window, m_armor);
}

// ============================================================
// destroy — 摧毁导弹（破片云）
// ============================================================
void Missile::destroy() {
    m_destroyed = true;
    if (m_particles) {
        float totalMass = getTotalMass();
        int count = static_cast<int>(std::sqrt(totalMass) * 2.f);
        if (count < 5)  count = 5;
        if (count > 200) count = 200;
        float speed = std::sqrt(velocity.x * velocity.x + velocity.y * velocity.y);
        m_particles->emit(
            position, velocity,
            sf::Vector2f(0.f, -1.f),
            360.f,
            speed * 0.3f, 50.f,
            count,
            0.8f, 0.3f,
            m_isInterceptor ? sf::Color(100, 200, 255) : sf::Color(255, 200, 80)
        );
    }
}

// ============================================================
// 近炸引信 — 导弹自决（读距离，进空爆半径即引爆）
// 原 processCollisions 近炸段内聚到导弹自身：导弹不是弹射物，不靠板级几何。
// ============================================================
bool Missile::resolveProximityFuse(const std::vector<ArmorSystem*>& allTargets,
                                  std::list<Missile>& missiles) {
    // 近炸判定条件：近炸引信 + 非动能弹头 + 有活目标（调用方已保证 target 存在）
    if (m_fuze != FuzeMode::Proximity) return false;
    if (m_warhead && m_warhead->isKinetic()) return false;  // 动能弹不近炸（碰炸蜕皮）
    if (!m_target || m_target->isDead()) return false;
    ArmorSystem* tgtArmor = m_target->getArmorSystem();
    if (!tgtArmor) return false;

    sf::Vector2f tc = m_target->getPosition();
    sf::FloatRect tb = m_target->getBounds();
    float targetSize = (tb.size.x > tb.size.y) ? tb.size.x : tb.size.y;
    float triggerR = targetSize + m_proxFuseDist;

    sf::Vector2f disp = position - m_prevPos;
    if (disp.x == 0.f && disp.y == 0.f) disp = velocity * 0.016f;
    sf::Vector2f nextPos = position + disp;
    float nd2 = (nextPos.x - tc.x) * (nextPos.x - tc.x)
              + (nextPos.y - tc.y) * (nextPos.y - tc.y);
    if (nd2 < triggerR * triggerR) {
        detonate(allTargets, missiles);
        return true;
    }
    return false;
}

// ============================================================
// 引爆 — 委托给战斗部（伤害+视听由战斗部自内置）
// ============================================================
void Missile::detonate(const std::vector<ArmorSystem*>& allTargets,
                       std::list<Missile>& missiles) {
    m_destroyed = true;  // 弹头引爆，不另加粒子（防与爆炸特效干扰）

    if (!m_warhead) return;

    DetonationContext ctx{
        position, velocity * 0.1f,
        allTargets, missiles, ownerType
    };
    m_warhead->detonate(ctx);
}

bool Missile::isDead() const {
    if (m_destroyed) return true;
    // 燃料耗尽后 5 秒自毁
    if (getPropellantMass() <= 0.f && selfDestructTimer >= 5.0f) return true;
    // 任意一片甲片破甲超过脆弱阈值(5%, 与储罐同源) → 命中即失效。
    // 导弹很脆弱: 局部击穿即引爆, 不再按 75% 甲片级阈值耐活。
    for (const auto& plate : m_armor.GetPlates()) {
        if (plate.DestroyedRatio() > FragileBreachThreshold()) return true;
    }
    return false;
}

sf::FloatRect Missile::getBounds() const { return m_armor.GetAABB(); }

sf::FloatRect Missile::GetSweptAABB(float dt) const {
    // 半宽 = max(2×弹长, |vx*dt|)，即使导弹旋转也能兜住
    float halfExtent = m_bodyLength * 2.f;
    float halfW = std::max(halfExtent, std::abs(velocity.x * dt));
    float halfH = std::max(halfExtent, std::abs(velocity.y * dt));

    sf::Vector2f end = position + velocity * dt;
    float x0 = std::min(position.x, end.x) - halfW;
    float y0 = std::min(position.y, end.y) - halfH;
    float x1 = std::max(position.x, end.x) + halfW;
    float y1 = std::max(position.y, end.y) + halfH;
    return sf::FloatRect({x0, y0}, {x1 - x0, y1 - y0});
}

// ============================================================
// warHeadExplosion — 已删除。爆炸视听改由各战斗部自内置
// （核弹闪光+音效、破片走破片机制、动能无视听）。
// ============================================================

// 出线析构：确保 m_warhead（unique_ptr<Warhead>）在此可见完整类型后释放。
Missile::~Missile() = default;

