#include "effects.h"
#include "core/Constants.h"   // Const::PI
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>

// 简单的随机浮点数生成器 [-1, 1]
float randomFloat() {
    return (rand() / (float)RAND_MAX) * 2.f - 1.f;
}

void ParticleSystem::emit(sf::Vector2f pos, sf::Vector2f emitterVelocity, sf::Vector2f direction, float spreadAngle, float baseSpeed, float speedVar, int count, float avgLifetime, float lifeVar, sf::Color color) {
    // ★ 全局数量上限：爆炸/烧蚀同时爆发时防止 vector 无限增长
    static const size_t kMaxParticles = 10000;

    // 基准角度
    float baseAngle = std::atan2(direction.y, direction.x);

    for (int i = 0; i < count; ++i) {
        if (particles.size() >= kMaxParticles) break;

        Particle p;

        // 1. 位置微小抖动
        sf::Vector2f posOffset(randomFloat() * 5.f, randomFloat() * 5.f);
        p.position = pos + posOffset;

        // 2. 角度散射
        float angleOffset = (randomFloat() * spreadAngle) * (Const::PI / 180.f); 
        float finalAngle = baseAngle + angleOffset;
        sf::Vector2f emitDir(std::cos(finalAngle), std::sin(finalAngle));

        // 3. 速度差异
        float finalSpeed = baseSpeed + randomFloat() * speedVar;
        sf::Vector2f relativeVelocity = emitDir * finalSpeed;

        // 4. 矢量叠加 (继承发射器的一部分速度，这里以100%继承为例)
        p.velocity = emitterVelocity + relativeVelocity;

        // 5. 寿命方差
        p.maxLifetime = avgLifetime + randomFloat() * lifeVar;
        p.maxLifetime = std::max(0.1f, p.maxLifetime);
        p.lifetime = p.maxLifetime;

        p.color = color;

        // 6. 大小（★单位 = 屏幕像素；draw 里按 px→world 换算，与 zoom 解耦）
        p.size = 3.f + (randomFloat() + 1.f) * 2.f; // 3-7 像素随机

        particles.push_back(p);
    }
}

void ParticleSystem::update(float dt) {
    // swap-and-pop：死粒子换到末尾再删除，避免中段 erase 的 O(n²) 搬移
    for (size_t i = 0; i < particles.size(); ) {
        particles[i].lifetime -= dt;
        if (particles[i].lifetime <= 0.f) {
            particles[i] = particles.back();
            particles.pop_back();
        } else {
            ++i;
        }
    }
}

// 帧末运动学推进：位置是粒子唯一的运动学量（发射/寿命/剔除都在 update）。
void ParticleSystem::updateKinematics(float dt) {
    for (auto& p : particles)
        p.position += p.velocity * dt;
}

// ============================================================
// 共享柔光光晕贴图 — 径向软边圆盘 (方案 B)
//   全进程共享一份，运行期用 sf::Image 生成一次。
//   中心 alpha=1、边缘平滑衰减到 0 → 采样即得柔光 halo。
//   不依赖 shader，无全屏 pass，开销只随实际可见粒子填充面积增长。
// ============================================================
namespace {
constexpr int    kGlowTexSize = 64;
// 光晕四边形半宽 = p.size(像素) × kGlowScale。贴图的 alpha 在 r=1（内切圆）处
// 已经衰减到 0，所以这个倍数就是"含淡尾的可见半径"。1.8 → 1.25 把每粒子覆盖
// 面积砍到 48%，而亮核（r<0.6）完整保留，边缘仍是平滑到 0，无硬边。
constexpr float  kGlowScale   = 1.25f;
// 加法混合下顶点 α 低于此值 ≈ 不可见（写入后也算白算）。
constexpr float  kMinAlpha    = 2.f;

// GLSL smoothstep 等价（0~1 内插）
float smoothStep(float e0, float e1, float x) {
    float t = std::max(0.f, std::min(1.f, (x - e0) / (e1 - e0)));
    return t * t * (3.f - 2.f * t);
}

const sf::Texture& glowTexture() {
    static sf::Texture tex = [] {
        sf::Image img;
        img.resize({kGlowTexSize, kGlowTexSize}, sf::Color::Transparent);
        for (unsigned int y = 0; y < kGlowTexSize; ++y) {
            for (unsigned int x = 0; x < kGlowTexSize; ++x) {
                float cx = (x + 0.5f - kGlowTexSize * 0.5f) / (kGlowTexSize * 0.5f);
                float cy = (y + 0.5f - kGlowTexSize * 0.5f) / (kGlowTexSize * 0.5f);
                float r  = std::sqrt(cx * cx + cy * cy);  // 内切圆半径 1，四角 >1
                float a  = 0.f;
                if (r < 1.f) {
                    // 高斯亮核 + 接近边缘的平滑截断（避免正方形硬边）
                    float g = std::exp(-r * r * 2.f);
                    float w = 1.f - smoothStep(0.6f, 1.f, r);
                    a = g * w;
                }
                std::uint8_t v = static_cast<std::uint8_t>(a * 255.f);
                img.setPixel({x, y}, sf::Color(255, 255, 255, v));  // 形状走 alpha，颜色由顶点着色乘
            }
        }
        sf::Texture t;
        (void)t.loadFromImage(img);
        t.setSmooth(true);
        return t;
    }();
    return tex;
}
} // namespace

// ============================================================
// 渲染 — 单批次加法光晕
// ------------------------------------------------------------
// 成本模型（原实现的病根，也是"顶点数没变却卡到爆"的原因）：
//   每个粒子 = 一个半宽 s 的加法混合四边形，而 s 被当成【世界单位】用，
//   于是屏幕上的覆盖面积 ∝ (s / zoom)²，与 zoom 成平方反比。
//     2000 粒子 @ zoom=1   ≈ 0.7 屏
//     2000 粒子 @ zoom=0.5 ≈ 2.6 屏
//     2000 粒子 @ zoom=0.25≈ 10.5 屏
//     2000 粒子 @ zoom=0.1 ≈ 66 屏
//   加法混合没有遮挡/深度剔除，每个被覆盖像素都要跑完整的纹理采样 + ROP，
//   所以同规模下耗时差两个数量级。**批渲染（1 个 draw call）早就做到了，
//   draw call 数从来不是这里的瓶颈，fill（光栅化面积）才是。**
//
// 现在的做法：
//   1) size 的语义就是「屏幕像素」（emit 处注释的原意），绘制时乘 px2world
//      → 覆盖面积与 zoom 完全解耦，硬上界 = Σ(2·size·kGlowScale)² 像素
//      （2000 粒子 × 最多 306px ≈ 0.32 屏 @1600×1200，与 zoom 无关）。
//   2) 持久顶点缓冲（成员 m_quadBuf）：每帧 0 次分配/释放（旧代码每帧
//      malloc/free ~240KB）。
//      ★ 注意 sf::VertexArray 在 SFML 里【不走 VBO】：VertexArray::draw 会退化为
//      RenderTarget::draw(const Vertex*, count, type, states) → 客户端顶点数组
//      （glVertexPointer/glColorPointer/glTexCoordPointer + glDrawArrays），顶点由
//      驱动在 draw 时拷进暂存区。所以这里既没有"VBO 重建"也没有
//      "glBufferSubData 隐式同步"的坑；唯一的传输成本就是那次 ~240KB 拷贝，
//      而它已被 /resize(gi)/ 按真正可见的粒子数裁小。（顺带：RenderStates 的
//      coordinateType 默认是 Pixels，所以下面 texCoords 用 0..uMax 像素坐标是对的。）
//   3) 不可见（α→0）/在剔除矩形外（含自身半径与旋转余量）的粒子直接跳过，
//      不写顶点、不上传。
//
// 为什么不用「半分辨率 RT + 一次合成」（bloom / 子弹那套）：那套的固定成本
// 是一次全屏加法合成（≈0.5~1ms @1600×1200），只有 Σ面积 ≫ 屏幕时才划得来；
// 这里 Σ面积 已被 (1) 钉死在 1 屏以内，加 RT 反而更慢。若将来粒子预算放大
// 5~10 倍，再改成 1/2 或 1/4 分辨率 RT 批量（几何代码不变，只改目标）。
// ============================================================
void ParticleSystem::draw(sf::RenderTarget& target) const {
    if (particles.empty()) return;

    // ── 屏幕像素 → 世界单位换算（用 viewport 实际像素宽，viewport 不满也对）──
    const sf::View&     view     = target.getView();
    const sf::Vector2f  viewSize = view.getSize();
    const sf::Vector2u  pix      = target.getSize();
    if (viewSize.x <= 0.f || viewSize.y <= 0.f || pix.x == 0 || pix.y == 0) return;
    const sf::FloatRect vp  = view.getViewport();
    const float         pxW = static_cast<float>(pix.x) * vp.size.x;
    if (pxW <= 0.f) return;
    const float px2world = viewSize.x / pxW;        // 1 像素 = 多少世界单位
    const float unitHalf = kGlowScale * px2world;   // size = 1 像素 对应的世界半宽

    // ── 剔除矩形（世界坐标；view 不旋转，再加半个视野的余量以兼容将来旋转）──
    const sf::Vector2f vc = view.getCenter();
    const float margin = 0.5f * std::max(viewSize.x, viewSize.y);
    const float cullL = vc.x - viewSize.x * 0.5f - margin;
    const float cullR = vc.x + viewSize.x * 0.5f + margin;
    const float cullT = vc.y - viewSize.y * 0.5f - margin;
    const float cullB = vc.y + viewSize.y * 0.5f + margin;

    const sf::Texture& gtex = glowTexture();
    const float uMax = static_cast<float>(gtex.getSize().x);
    const float vMax = static_cast<float>(gtex.getSize().y);

    // ★ 复用成员缓冲（容量只增不减），稳定后每帧 0 次分配
    sf::VertexArray& glows = m_quadBuf;
    glows.resize(particles.size() * 6);
    size_t gi = 0;
    for (const auto& p : particles) {
        float s = p.size * unitHalf;
        // 中心更亮以承担视觉主体；随生命周期淡出
        uint8_t a = static_cast<std::uint8_t>(230.f * (p.lifetime / p.maxLifetime));
        sf::Color col = p.color; col.a = a;

        float x = p.position.x, y = p.position.y;
        float l = x - s, r = x + s, t = y - s, b = y + s;
        // 剔除：加法混合下 α 太小不可见；整体在剔除矩形外则无贡献
        if (a < kMinAlpha ||
            x + s < cullL || x - s > cullR ||
            y + s < cullT || y - s > cullB) continue;

        // 轴对齐采样共享圆盘贴图（光晕旋转不可见）
        glows[gi+0].position = {l, t}; glows[gi+0].texCoords = {0.f,   0.f};   glows[gi+0].color = col;
        glows[gi+1].position = {r, t}; glows[gi+1].texCoords = {uMax,  0.f};   glows[gi+1].color = col;
        glows[gi+2].position = {l, b}; glows[gi+2].texCoords = {0.f,   vMax};  glows[gi+2].color = col;
        glows[gi+3].position = {r, t}; glows[gi+3].texCoords = {uMax,  0.f};   glows[gi+3].color = col;
        glows[gi+4].position = {r, b}; glows[gi+4].texCoords = {uMax,  vMax};  glows[gi+4].color = col;
        glows[gi+5].position = {l, b}; glows[gi+5].texCoords = {0.f,   vMax};  glows[gi+5].color = col;
        gi += 6;
    }
    if (gi == 0) { glows.resize(0); return; }
    glows.resize(gi);            // 只上传真正可见粒子的顶点

    sf::RenderStates gStates;
    gStates.blendMode = sf::BlendAdd;
    gStates.texture   = &gtex;
    target.draw(glows, gStates);
}
