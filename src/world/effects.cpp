#include "effects.h"
#include <cmath>
#include <cstdlib>

// 简单的随机浮点数生成器 [-1, 1]
float randomFloat() {
    return (rand() / (float)RAND_MAX) * 2.f - 1.f;
}

const float PI = 3.14159265f;

void ParticleSystem::emit(sf::Vector2f pos, sf::Vector2f emitterVelocity, sf::Vector2f direction, float spreadAngle, float baseSpeed, float speedVar, int count, float avgLifetime, float lifeVar, sf::Color color) {
    // ★ 全局数量上限：爆炸/烧蚀同时爆发时防止 vector 无限增长
    static const size_t kMaxParticles = 2000;

    // 基准角度
    float baseAngle = std::atan2(direction.y, direction.x);

    for (int i = 0; i < count; ++i) {
        if (particles.size() >= kMaxParticles) break;

        Particle p;

        // 1. 位置微小抖动
        sf::Vector2f posOffset(randomFloat() * 5.f, randomFloat() * 5.f);
        p.position = pos + posOffset;

        // 2. 角度散射
        float angleOffset = (randomFloat() * spreadAngle) * (PI / 180.f); 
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

        // 6. 大小与随机初始旋转（防止死板）
        p.size = 3.f + (randomFloat() + 1.f) * 2.f; // 3-7 像素随机
        p.rotation = (randomFloat() + 1.f) * 180.f; // 0-360度随机初始角
        p.rotSpeed = randomFloat() * 360.f;        // 随机旋转速度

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
            particles[i].position += particles[i].velocity * dt;
            particles[i].rotation += particles[i].rotSpeed * dt; // 旋转更新
            ++i;
        }
    }
}

#include <cstdint>

// ============================================================
// 共享柔光光晕贴图 — 径向软边圆盘 (方案 B)
//   全进程共享一份，运行期用 sf::Image 生成一次。
//   中心 alpha=1、边缘平滑衰减到 0 → 采样即得柔光 halo。
//   不依赖 shader，无全屏 pass，开销只随实际可见粒子填充面积增长。
// ============================================================
namespace {
constexpr int    kGlowTexSize = 64;
constexpr float  kGlowScale   = 1.8f;  // 光晕半宽 = p.size × kGlowScale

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

void ParticleSystem::draw(sf::RenderWindow& window) const {
    // ★ 单次 VertexArray 批渲染（每粒子一个 quad = 2 三角形 = 6 顶点），
    //   替代逐粒子 draw call。SFML 3 无 Quads，用 Triangles 拼四边形。
    //   只渲染 additive 柔光光晕（无核），单 draw call、无全屏 pass，
    //   开销 ≈ 实际可见粒子覆盖面积，天然有界。
    if (particles.empty()) return;

    const sf::Texture& gtex = glowTexture();
    const float uMax = static_cast<float>(gtex.getSize().x);
    const float vMax = static_cast<float>(gtex.getSize().y);

    sf::VertexArray glows(sf::PrimitiveType::Triangles, particles.size() * 6);
    size_t gi = 0;
    for (const auto& p : particles) {
        float s = p.size * kGlowScale;
        // 中心更亮以承担视觉主体；随生命周期淡出
        uint8_t a = static_cast<std::uint8_t>(230.f * (p.lifetime / p.maxLifetime));
        sf::Color col = p.color; col.a = a;

        float x = p.position.x, y = p.position.y;
        float l = x - s, r = x + s, t = y - s, b = y + s;
        // 轴对齐采样共享圆盘贴图（光晕旋转不可见，忽略 rotation）
        glows[gi+0].position = {l, t}; glows[gi+0].texCoords = {0.f,   0.f};   glows[gi+0].color = col;
        glows[gi+1].position = {r, t}; glows[gi+1].texCoords = {uMax,  0.f};   glows[gi+1].color = col;
        glows[gi+2].position = {l, b}; glows[gi+2].texCoords = {0.f,   vMax};  glows[gi+2].color = col;
        glows[gi+3].position = {r, t}; glows[gi+3].texCoords = {uMax,  0.f};   glows[gi+3].color = col;
        glows[gi+4].position = {r, b}; glows[gi+4].texCoords = {uMax,  vMax};  glows[gi+4].color = col;
        glows[gi+5].position = {l, b}; glows[gi+5].texCoords = {0.f,   vMax};  glows[gi+5].color = col;
        gi += 6;
    }
    sf::RenderStates gStates;
    gStates.blendMode = sf::BlendAdd;
    gStates.texture   = &gtex;
    window.draw(glows, gStates);
}
