#include "Bullet.h"
#include "../world/Bloom.h"
#include <algorithm>

namespace {

// 航迹 5 点的亮度权重：头(当前位置)最亮，向后线性降到 0（= 尾部自然收尖）。
// ★ 只给光晕（addBloom）用：曳光自己的权重按"实际取几个点"现算（见 drawTracer），
//   因为按指示缩短拖尾后两点数不一样，写死表反而要处处同步。
constexpr float kTrailW[5] = {1.f, 0.9f, 0.7f, 0.4f, 0.f};

// 曳光条带的【像素宽度下限】：真实半宽 = 弹丸半径（80mm 炮 ≈0.04m），
// 屏幕上不足 1 像素 → 远看会整条消失，故设一个下限兜住。
// ★ 常量（AGENT.md：由你审定）：3px。改它会直接改变"曳光看起来多粗"。
constexpr float TRACER_MIN_PX = 3.f;

// 曳光【宽度缩放】：数据里的 tracerWidth 是"满宽"（本关 = 8，即 8 米），
// 按指示"再剧烈缩小一些"→ 乘这个系数。改它 = 改曳光整体粗细。
// ★ 常量（AGENT.md：由你审定）：0.25（缩到 1/4）。
constexpr float TRACER_WIDTH_SCALE = 0.25f;

// 曳光【拖尾长度】= 取几个物理帧的历史点（头之外）。
// ★ 按指示缩短：原先取满 4 个，现为 2 个（拖尾约为原来的一半长）。
//   这是纯时间长度，故子弹越快、拖尾在世界里越长（与真实曳光一致）。
constexpr int TRACER_TICKS = 2;

} // namespace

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

void Bullet::ApplyPenetration(float exitLength_m, float plateDensity) {
    // exitLength 是装甲材料等效长度，换算回弹丸材料长度
    float newLength = exitLength_m * plateDensity / m_material->density;
    if (newLength >= m_length) return;  // 打到孔, 不变
    m_length = newLength;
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

void Bullet::addBloom(BloomRenderer& bloom) const {
    if (!active) return;
    float base = (ownerType == 0) ? 2.0f : 0.7f;
    // ★ 寿命末尾淡出：剩余寿命 <1.s 时亮度线性 1→0（乘性，适配任意初始亮度）
    base *= std::clamp(mTime / 1.f, 0.f, 1.f);
    if (base <= 0.01f) return;

    // 头部(当前位置)最亮，向 4 个历史点线性降到 0（权重见 kTrailW）
    const float headLevel = std::min(base, 1.f);   // 头饱和保护, 保留渐变

    sf::Vector2f pts[5];  pts[0] = position;
    std::uint8_t alpha[5]; alpha[0] = static_cast<std::uint8_t>(255.f * headLevel);
    for (int i = 1; i < 5; ++i) {
        pts[i] = past[i - 1];
        alpha[i] = static_cast<std::uint8_t>(255.f * headLevel * kTrailW[i]);
    }
    bloom.addBatchedRibbon(pts, alpha, m_color, m_tracerWidth);
}

// ============================================================
// 曳光（不走 bloom，直接画细条带）
// ============================================================
// ★ 与 addBloom 的区别只在"有没有光晕"：本弹是曳光弹，目标是【看得清轨迹】，
//   而 bloom 出来是一团糊开的黄色光晕，且其模糊半径是全局的、无法给单发子弹收小。

void Bullet::drawTracer(sf::RenderTarget& target, float worldPerPixel) const {
    if (!active) return;

    const float fade = std::clamp(mTime / 1.f, 0.f, 1.f);   // 与 addBloom 同一淡出口径
    if (fade <= 0.01f) return;

    // ★ 宽度：数据满宽 × 缩放系数，并与"至少 TRACER_MIN_PX 像素"取大。
    const float half = std::max(m_tracerWidth * TRACER_WIDTH_SCALE,
                                TRACER_MIN_PX * worldPerPixel * 0.5f);

    sf::Vector2f pts[5];   pts[0] = position;
    for (int i = 1; i <= TRACER_TICKS; ++i) pts[i] = past[i - 1];
    const int n = TRACER_TICKS + 1;          // 头 + TRACER_TICKS 个历史点

    // 逐点求法向 → 三角带。亮度沿拖尾线性收敛到 0（尾部自然收尖），
    // 由点数现算而不查表：改 TRACER_TICKS 不必同步改权重。
    sf::VertexArray va(sf::PrimitiveType::TriangleStrip, static_cast<std::size_t>(2 * n));
    for (int i = 0; i < n; ++i) {
        const sf::Vector2f a = pts[std::max(i - 1, 0)];
        const sf::Vector2f b = pts[std::min(i + 1, n - 1)];
        sf::Vector2f dir = b - a;
        const float len = dir.length();
        if (len > 1e-6f) dir /= len; else dir = sf::Vector2f(1.f, 0.f);
        // 形状：中段最宽、两端收成尖 ——【针状/梭形】，避免头尾被切成方块。
        // 宽度与亮度【解耦】：形状是梭形，而亮度仍沿拖尾收敛（弹头那端最亮）。
        const float t     = static_cast<float>(i) / static_cast<float>(n - 1);
        const float shape = std::min(t, 1.f - t) * 2.f;   // 两端 = 0，中段 = 1
        const sf::Vector2f off(-dir.y * half * shape, dir.x * half * shape);

        const float w = 1.f - t;
        sf::Color c = m_color;
        c.a = static_cast<std::uint8_t>(255.f * w * fade);
        // 逐字段赋值而不用 Vertex(pos,color) 构造：SFML 3 的那个重载签名已变
        va[2 * i].position     = pts[i] + off;
        va[2 * i].color        = c;
        va[2 * i + 1].position = pts[i] - off;
        va[2 * i + 1].color    = c;
    }
    target.draw(va);
}
