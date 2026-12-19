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

void ParticleSystem::emit(sf::Vector2f pos, sf::Vector2f emitterVelocity, sf::Vector2f direction, float spreadAngle, float baseSpeed, float speedVar, int count, float avgLifetime, float lifeVar, sf::Color color, sf::Color colorMax) {
    // ★ 全局数量上限
    static const size_t kMaxParticles = 10000;

    float baseAngle = std::atan2(direction.y, direction.x);

    for (int i = 0; i < count; ++i) {
        if (particles.size() >= kMaxParticles) break;

        Particle p;

        sf::Vector2f posOffset(randomFloat() * 5.f, randomFloat() * 5.f);
        p.position = pos + posOffset;

        float angleOffset = (randomFloat() * spreadAngle) * (Const::PI / 180.f); 
        float finalAngle = baseAngle + angleOffset;
        sf::Vector2f emitDir(std::cos(finalAngle), std::sin(finalAngle));

        float finalSpeed = baseSpeed + randomFloat() * speedVar;
        sf::Vector2f relativeVelocity = emitDir * finalSpeed;

        p.velocity = emitterVelocity + relativeVelocity;

        p.maxLifetime = avgLifetime + randomFloat() * lifeVar;
        p.maxLifetime = std::max(0.1f, p.maxLifetime);
        p.lifetime = p.maxLifetime;

        p.color = color;
        if (colorMax.a != 0) {
            const float t = 0.5f * (randomFloat() + 1.f);
            p.color = sf::Color(
                static_cast<std::uint8_t>(color.r + (colorMax.r - color.r) * t),
                static_cast<std::uint8_t>(color.g + (colorMax.g - color.g) * t),
                static_cast<std::uint8_t>(color.b + (colorMax.b - color.b) * t),
                color.a);
        }

        // 6. 大小（★单位 = 屏幕像素；draw 里按 px→world 换算，与 zoom 解耦）
        p.size = 3.f + (randomFloat() + 1.f) * 2.f;

        particles.push_back(p);
    }
}

void ParticleSystem::update(float dt) {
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

void ParticleSystem::updateKinematics(float dt) {
    for (auto& p : particles)
        p.position += p.velocity * dt;
}

namespace {
constexpr int    kGlowTexSize = 64;
constexpr float  kGlowScale   = 1.25f;
constexpr float  kMinAlpha    = 2.f;

float smoothStep(float e0, float e1, float x) {
    float t = std::max(0.f, std::min(1.f, (x - e0) / (e1 - e0)));
    return t * t * (3.f - 2.f * t);
}

}  // namespace

const sf::Texture& sharedGlowTexture() {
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

// ============================================================
// 渲染 — 单批次加法光晕
// ------------------------------------------------------------
void ParticleSystem::draw(sf::RenderTarget& target) const {
    if (particles.empty()) return;

    const sf::View&     view     = target.getView();
    const sf::Vector2f  viewSize = view.getSize();
    const sf::Vector2u  pix      = target.getSize();
    if (viewSize.x <= 0.f || viewSize.y <= 0.f || pix.x == 0 || pix.y == 0) return;
    const sf::FloatRect vp  = view.getViewport();
    const float         pxW = static_cast<float>(pix.x) * vp.size.x;
    if (pxW <= 0.f) return;
    const float px2world = viewSize.x / pxW;        // 1 像素 = 多少世界单位
    const float unitHalf = kGlowScale * px2world;   // size = 1 像素 对应的世界半宽

    const sf::Vector2f vc = view.getCenter();
    const float margin = 0.5f * std::max(viewSize.x, viewSize.y);
    const float cullL = vc.x - viewSize.x * 0.5f - margin;
    const float cullR = vc.x + viewSize.x * 0.5f + margin;
    const float cullT = vc.y - viewSize.y * 0.5f - margin;
    const float cullB = vc.y + viewSize.y * 0.5f + margin;

    const sf::Texture& gtex = sharedGlowTexture();
    const float uMax = static_cast<float>(gtex.getSize().x);
    const float vMax = static_cast<float>(gtex.getSize().y);

    // ★ 复用成员缓冲（容量只增不减），稳定后每帧 0 次分配
    sf::VertexArray& glows = m_quadBuf;
    glows.resize(particles.size() * 6);
    size_t gi = 0;
    for (const auto& p : particles) {
        float s = p.size * unitHalf;
        uint8_t a = static_cast<std::uint8_t>(230.f * (p.lifetime / p.maxLifetime));
        sf::Color col = p.color; col.a = a;

        float x = p.position.x, y = p.position.y;
        float l = x - s, r = x + s, t = y - s, b = y + s;
        if (a < kMinAlpha ||
            x + s < cullL || x - s > cullR ||
            y + s < cullT || y - s > cullB) continue;

        glows[gi+0].position = {l, t}; glows[gi+0].texCoords = {0.f,   0.f};   glows[gi+0].color = col;
        glows[gi+1].position = {r, t}; glows[gi+1].texCoords = {uMax,  0.f};   glows[gi+1].color = col;
        glows[gi+2].position = {l, b}; glows[gi+2].texCoords = {0.f,   vMax};  glows[gi+2].color = col;
        glows[gi+3].position = {r, t}; glows[gi+3].texCoords = {uMax,  0.f};   glows[gi+3].color = col;
        glows[gi+4].position = {r, b}; glows[gi+4].texCoords = {uMax,  vMax};  glows[gi+4].color = col;
        glows[gi+5].position = {l, b}; glows[gi+5].texCoords = {0.f,   vMax};  glows[gi+5].color = col;
        gi += 6;
    }
    if (gi == 0) { glows.resize(0); return; }
    glows.resize(gi);

    sf::RenderStates gStates;
    gStates.blendMode = sf::BlendAdd;
    gStates.texture   = &gtex;
    target.draw(glows, gStates);
}
