#include "Bullet.h"
#include "../world/Bloom.h"
#include <algorithm>

Bullet::Bullet(sf::Vector2f pos, sf::Vector2f vel, int id,
               const Material* projMat, float radius_m, float length_m,
               int ownerType, sf::Color color,
               float lifetime,
               const WarheadDef* warhead, float burstHeight_m, float fuseTime_s)
    : position(pos)
    , velocity(vel)   // 散布属炮管（Gun::tryFire）；本类不抖 ⇒ 破片天然零散布
    , m_color(color)
    , m_material(projMat)
    , m_length(length_m)
    , m_radius(radius_m)
    // ★ 每米质量 = ρ·π·r²（长度取 1 m，复用 Material.h 的唯一质量公式）
    , m_massPerLength(CylinderMassKg(projMat->density, radius_m, 1.f))
    , m_tracerWidth(radius_m)   // 曳光半宽 = 弹丸半径（口径唯一，待“3px 下限”定案时改这里）
    , Id(id), ownerType(ownerType)
    , mTime(lifetime)
    , m_warhead(warhead)
    , m_burstHeight(burstHeight_m)
    , m_fuseTimer(fuseTime_s)
{
    // 历史预填出生点，使头几帧曳光退化为短点而非乱连
    for (int i = 0; i < 4; ++i) past[i] = position;
}

void Bullet::ApplyPenetration(float exitLength_m, float plateDensity, float newSpeed_mps) {
    // exitLength 是装甲材料等效长度，换算回弹丸材料长度
    float newLength = exitLength_m * plateDensity / m_material->density;
    if (newLength >= m_length) return;  // 打到孔, 不变
    m_length = newLength;

    // 冲塞弹性碰撞后的残余速度：方向不变，只改速率（碰撞结果，非外力）
    if (newSpeed_mps <= 0.f) { velocity = {0.f, 0.f}; return; }
    float sp = std::sqrt(velocity.x * velocity.x + velocity.y * velocity.y);
    if (sp > 1e-4f) velocity *= (newSpeed_mps / sp);
    else            velocity = {newSpeed_mps, 0.f};
}

// 曳光参考系同步（每 tick 由世界层对着观察者=玩家调用一次）。
// ★ 首次调用把构造预填的【世界坐标】past 整体转为【相对坐标】；此后只换参考原点、
//   不再动 past —— 旧段因而固定在观察者参考系里, 呈曝光痕而非世界划痕。
void Bullet::setTrailOrigin(sf::Vector2f ref) {
    if (!m_trailInit) {
        for (auto& p : past) p -= ref;
        m_trailInit = true;
    }
    m_trailRef = ref;
}

// 命中定格：位置当场写入（物理阶段）—— 命中帧就能画在命中点上。
void Bullet::Kill(sf::Vector2f deathWorldPos) {
    m_dying = true;
    pushPast(position);              // 最后一个实弹位置进历史
    position = deathWorldPos;        // 曳光延伸到命中点
}

void Bullet::updateKinematics(float deltaTime) {
    // ★ 本函数是弹丸位姿的唯一写点（每 tick 末一次，晚于 render）——
    //   本帧的碰撞检测与绘制读到的都是推进前的同一份位姿。
    // 已定格：本 tick 末退休（下一 tick 物理阶段被回收）。
    if (m_dying) {
        active = false;
        return;
    }
    pushPast(position);                  // 旧位置进入历史(t-1)
    position += velocity * deltaTime;
    mTime -= deltaTime;
    if (mTime <= 0.f) active = false;
}

void Bullet::addBloom(BloomRenderer& bloom, const sf::FloatRect& viewRect) const {
    if (!active) return;
    float base = (ownerType == 0) ? 2.0f : 0.7f;
    // ★ 寿命末尾淡出：剩余寿命 <1.s 时亮度线性 1→0（乘性，适配任意初始亮度）
    base *= std::clamp(mTime / 1.f, 0.f, 1.f);
    if (base <= 0.01f) return;

    // 头部(当前位置)最亮，向 4 个历史点线性降到 0：权重 100/90/70/40/0
    const float w[5] = {1.f, 0.9f, 0.7f, 0.4f, 0.f};
    const float headLevel = std::min(base, 1.f);   // 头饱和保护, 保留渐变

    sf::Vector2f pts[5];  pts[0] = position;
    std::uint8_t alpha[5]; alpha[0] = static_cast<std::uint8_t>(255.f * headLevel);
    for (int i = 1; i < 5; ++i) {
        pts[i] = past[i - 1] + m_trailRef;   // 相对偏移 → 世界坐标（加回观察者原点）
        alpha[i] = static_cast<std::uint8_t>(255.f * headLevel * w[i]);
    }

    // ── 视锥剔除：整条曳光（5 点包围盒）全在视口外 → 不生成顶点 ──
    float minX = pts[0].x, maxX = pts[0].x, minY = pts[0].y, maxY = pts[0].y;
    for (int i = 1; i < 5; ++i) {
        minX = std::min(minX, pts[i].x); maxX = std::max(maxX, pts[i].x);
        minY = std::min(minY, pts[i].y); maxY = std::max(maxY, pts[i].y);
    }
    if (maxX < viewRect.position.x ||
        minX > viewRect.position.x + viewRect.size.x ||
        maxY < viewRect.position.y ||
        minY > viewRect.position.y + viewRect.size.y)
        return;

    bloom.addBatchedRibbon(pts, alpha, m_color, m_tracerWidth);
}
