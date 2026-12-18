#include "HitFlash.h"
#include "../core/Constants.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace {

// ── 命中闪光可调参数（视觉表现，不参与物理）──────────────────────────
constexpr float kLifetime_s = 0.10f;                 // 光斑寿命 (s)
constexpr float kFullBrightnessEnergy_J = 1.0e8f;    // 亮度封顶的参考沉积能量 (J)
constexpr float kMinBrightnessIndex = 0.25f;         // 非零能量命中的最低亮度占比
constexpr float kZoomResponseExponent = 0.5f;        // 屏幕尺寸 ∝ 镜头放大倍率的此指数（1=完全物理）

// 单一居中光斑：从小而集中扩散为大而内部平缓的半透明圆。
constexpr float kRadiusStart_m = 3.f;                // 初始半径 (m)
constexpr float kRadiusEnd_m = 18.f;                 // 生命末端半径 (m)
constexpr int   kCircleSegments = 20;                // 圆周分段
constexpr int   kRadialBands = 6;                    // 径向分段（承载 alpha 轮廓的变化）
constexpr float kPeakAlpha = 180.f;                  // 初始中心峰值 alpha
constexpr float kDiffusePlateauStart = 0.25f;        // 扩散后期中心 alpha 平坦区（归一化半径）

const sf::Color kHotColor{255, 225, 150};            // 初期高温：暖黄
const sf::Color kCoolColor{255, 110, 50};            // 后期冷却：橙红

template <int N>
const std::array<sf::Vector2f, N>& unitCircle() {
    static const auto ring = [] {
        std::array<sf::Vector2f, N> out{};
        for (int i = 0; i < N; ++i) {
            const float a = Const::TWO_PI * static_cast<float>(i)
                          / static_cast<float>(N);
            out[i] = {std::cos(a), std::sin(a)};
        }
        return out;
    }();
    return ring;
}

float brightnessIndexFromEnergy(float energy_J) {
    if (!(energy_J > 0.f)) return 0.f;
    const float normalized = std::sqrt(std::min(energy_J / kFullBrightnessEnergy_J, 1.f));
    return kMinBrightnessIndex + (1.f - kMinBrightnessIndex) * normalized;
}

std::uint8_t scaledAlpha(float peak, float brightnessIndex, float fade) {
    const float a = std::clamp(peak * brightnessIndex * fade, 0.f, 255.f);
    return static_cast<std::uint8_t>(a);
}

sf::Color withAlpha(const sf::Color& color, std::uint8_t alpha) {
    return {color.r, color.g, color.b, alpha};
}

sf::Color mixColor(const sf::Color& a, const sf::Color& b, float t) {
    const float k = std::clamp(t, 0.f, 1.f);
    return {
        static_cast<std::uint8_t>(static_cast<float>(a.r) + (b.r - a.r) * k),
        static_cast<std::uint8_t>(static_cast<float>(a.g) + (b.g - a.g) * k),
        static_cast<std::uint8_t>(static_cast<float>(a.b) + (b.b - a.b) * k),
        255
    };
}

float smoothStep(float e0, float e1, float x) {
    const float t = std::clamp((x - e0) / (e1 - e0), 0.f, 1.f);
    return t * t * (3.f - 2.f * t);
}

// 时间越往后，中心密集的尖峰越让位于「平顶 + 柔边」的均匀扩散，
// 同时峰值衰减；不是保持同一剖面单纯放大、变浅。
float diffusionProfile(float normalizedRadius, float u) {
    const float x = std::clamp(normalizedRadius, 0.f, 1.f);
    const float sharp = std::pow(1.f - x * x, 3.f);
    const float diffuse = 1.f - smoothStep(kDiffusePlateauStart, 1.f, x);
    const float blend = smoothStep(0.f, 1.f, u);
    return sharp * (1.f - blend) + diffuse * blend;
}

}  // namespace

void HitFlashSystem::spawn(sf::Vector2f worldPos, sf::Vector2f inheritedVelocity,
                           float depositedEnergy_J) {
    const float index = brightnessIndexFromEnergy(depositedEnergy_J);
    if (index <= 0.f) return;
    m_flashes.push_back({worldPos, inheritedVelocity, 0.f, index});
}

void HitFlashSystem::update(float dt) {
    for (std::size_t i = 0; i < m_flashes.size();) {
        Flash& f = m_flashes[i];
        f.age += dt;
        if (f.age >= kLifetime_s) {
            f = m_flashes.back();
            m_flashes.pop_back();
        } else {
            ++i;
        }
    }
}

void HitFlashSystem::draw(sf::RenderTarget& target) const {
    m_vertices.clear();
    if (m_flashes.empty()) return;

    const sf::View& view = target.getView();
    const sf::Vector2f viewSize = view.getSize();
    const sf::Vector2u pix = target.getSize();
    const sf::FloatRect vp = view.getViewport();
    const float pxW = static_cast<float>(pix.x) * vp.size.x;
    if (viewSize.x <= 0.f || viewSize.y <= 0.f || pxW <= 0.f) return;
    const float px2world = viewSize.x / pxW;
    const sf::Vector2f vc = view.getCenter();

    // 屏幕尺寸 ∝ zoom^-0.5：镜头放大 2 倍，闪光屏幕尺寸只放大 √2 倍。
    const float zoomGeometryScale = std::pow(px2world, 1.f - kZoomResponseExponent);
    const float maxRadius = kRadiusEnd_m * zoomGeometryScale;
    const auto& ring = unitCircle<kCircleSegments>();

    for (const Flash& f : m_flashes) {
        if (f.age >= kLifetime_s || f.brightnessIndex <= 0.f) continue;
        const float u = f.age / kLifetime_s;
        const float left = 1.f - u;
        const sf::Vector2f c = f.origin + f.velocity * f.age;
        if (c.x + maxRadius < vc.x - viewSize.x * 0.5f ||
            c.x - maxRadius > vc.x + viewSize.x * 0.5f ||
            c.y + maxRadius < vc.y - viewSize.y * 0.5f ||
            c.y - maxRadius > vc.y + viewSize.y * 0.5f)
            continue;

        const float expand = 1.f - left * left;
        const float radius = (kRadiusStart_m
                            + (kRadiusEnd_m - kRadiusStart_m) * expand)
                            * zoomGeometryScale;
        const float timeFade = left * left;

        // 每个径向边界只算一次，再连接成环带；中心亮、外缘完全透明。
        for (int band = 0; band < kRadialBands; ++band) {
            const float x0 = static_cast<float>(band) / static_cast<float>(kRadialBands);
            const float x1 = static_cast<float>(band + 1) / static_cast<float>(kRadialBands);
            const float r0 = radius * x0;
            const float r1 = radius * x1;
            const sf::Color col0 = withAlpha(
                mixColor(kHotColor, kCoolColor,
                         0.85f * u + 0.35f * x0 * x0),
                scaledAlpha(kPeakAlpha, f.brightnessIndex,
                            timeFade * diffusionProfile(x0, u)));
            const sf::Color col1 = withAlpha(
                mixColor(kHotColor, kCoolColor,
                         0.85f * u + 0.35f * x1 * x1),
                scaledAlpha(kPeakAlpha, f.brightnessIndex,
                            timeFade * diffusionProfile(x1, u)));

            for (int i = 0; i < kCircleSegments; ++i) {
                const int j = (i + 1) % kCircleSegments;
                const sf::Vector2f i0 = c + ring[i] * r0;
                const sf::Vector2f j0 = c + ring[j] * r0;
                const sf::Vector2f i1 = c + ring[i] * r1;
                const sf::Vector2f j1 = c + ring[j] * r1;
                m_vertices.append(sf::Vertex{i0, col0});
                m_vertices.append(sf::Vertex{i1, col1});
                m_vertices.append(sf::Vertex{j1, col1});
                if (band > 0) {   // 第一环 r0=0：只需中心扇，不补退化三角形
                    m_vertices.append(sf::Vertex{i0, col0});
                    m_vertices.append(sf::Vertex{j1, col1});
                    m_vertices.append(sf::Vertex{j0, col0});
                }
            }
        }
    }

    if (m_vertices.getVertexCount() == 0) return;
    sf::RenderStates states;
    states.blendMode = sf::BlendAdd;
    target.draw(m_vertices, states);
}

void HitFlashSystem::clear() {
    m_flashes.clear();
    m_vertices.clear();
}
