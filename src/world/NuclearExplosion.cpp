#include "NuclearExplosion.h"
#include "BattleWorld.h"
#include "ExhaustImpingement.h"
#include "../contract/WarheadDef.h"
#include "../core/Constants.h"
#include "../core/audio/music.h"     // 延迟到达的核爆声
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstddef>

namespace {

// ── 核爆闪光可调参数（纯视觉）──────────────────────────────────────
constexpr float kFlashBrightnessGain = 5.f;           // 核爆各发光层的统一亮度倍率
constexpr float kLifetime_s = 0.50f;                 // 总寿命 (s)
constexpr float kWhiteFlashDuration_s = 0.13f;       // 巨大白核急剧收缩的时长 (s)
constexpr float kBloomExpandDuration_s = 0.085f;     // 泛光极速占满最大值的时间 (s)
constexpr float kFlareDuration_s = 0.22f;            // 横向镜头拉丝余辉寿命 (s)
constexpr float kStarDuration_s = 0.28f;             // 四向星芒独立寿命 (s)
constexpr float kRingDuration_s = 0.16f;             // 极细脉冲辐射环寿命 (s)
constexpr float kSnowDuration_s = 0.15f;             // CCD 辐射雪花持续 (s)
constexpr float kHighlightHold = 0.24f;              // 基准峰值保持占比（10kt → 0.12s）
constexpr float kFinalRadiusScale = 0.55f;           // 余辉末端回收到的半径比例

// 过曝白核：第一帧就巨大，再急剧向内收缩（尺寸是纯视觉参数）。
constexpr float kWhiteCoreStartRadius_m = 180.f;
constexpr float kWhiteCoreEndRadius_m = 45.f;
constexpr float kCoreAlpha = 255.f;
constexpr float kCoreFalloffPower = 1.5f;

// 两层非线性径向泛光：内层电弧青白、外层冰蓝；幂律使中心更刺眼、外缘更干净。
constexpr float kInnerBloomStart_m = 120.f;
constexpr float kInnerBloomEnd_m = 300.f;
constexpr float kInnerBloomAlpha = 245.f;
constexpr float kOuterBloomStart_m = 230.f;
constexpr float kOuterBloomEnd_m = 620.f;
constexpr float kOuterBloomAlpha = 110.f;
constexpr int   kGlowSegments = 24;
constexpr int   kGlowBands = 4;

// 横向变形镜头拉丝：极扁、极宽，中心白、侧缘青蓝，向两端渐透明。
constexpr float kFlareLength_m = 760.f;
constexpr float kFlareOuterHalfHeight_m = 10.f;
constexpr float kFlareInnerHalfHeight_m = 3.5f;
constexpr float kFlareOuterAlpha = 150.f;
constexpr float kFlareInnerAlpha = 240.f;
constexpr float kFlareMinHalfHeightPx = 0.6f;

// 四向星芒：固定屏幕水平/垂直轴（同一镜头 PSF），非物理缩放仍为 0.5 次幂。
constexpr float kStarArmStart_m = 160.f;
constexpr float kStarArmEnd_m = 1100.f;
constexpr float kStarHalfWidth_m = 3.6f;
constexpr float kStarAlpha = 235.f;
constexpr float kStarZoomResponseExponent = 0.5f;
constexpr float kStarMinHalfWidthPx = 0.75f;

// 极细的 1.5px 脉冲环：向外扩到 10MJ/m² 辐射边界并破碎淡出。
constexpr int   kRingSegments = 64;
constexpr float kRingStartFraction = 0.06f;
constexpr float kRingHalfWidthPx = 0.75f;
constexpr float kRingAlpha = 200.f;
constexpr float kRingGapFraction = 0.15f;

// CCD 辐射雪花：每枚活跃早期爆炸每帧贡献若干 1~2px 亮点。
constexpr int   kSnowPerExplosion = 26;
constexpr int   kSnowMaxCount = 96;
constexpr float kSnowRefDistance_m = 1000.f;   // 10kt 在 1km 处达到满强度
constexpr float kSnowMinDistance_m = 1.f;      // 距离截断，避免除零
constexpr float kSoundMaxVolume = 600.f;       // 原核爆音量峰值
constexpr float kShockWaveSpeed_mps = 300000.f;// 冲击波“声速”：300 km/s

// 电弧色带：纯白 → 电弧青白 → 冰蓝 → 冷靛紫。
const sf::Color kPureWhite{255, 255, 255};
const sf::Color kArcWhite{225, 250, 255};
const sf::Color kArcCyan{150, 240, 255};
const sf::Color kIceBlue{95, 185, 255};
const sf::Color kColdIndigo{74, 56, 176};

// 辐射烧蚀（与闪光造型独立，保持原口径和原寿命）。
const float kRefYield_J = Warheads::NUKE_10KT.yield_J;
constexpr float kCloudFluence_Jpm2 = 1.0e7f;         // 烧蚀透明度参考能流 10MJ/m²
constexpr float kAblationLifetime_s = 0.40f;
constexpr float kRadiationTailMinScale = 1.5f;
constexpr float kRadiationTailExtraScale = 4.0f;
constexpr float kAblationHold = 0.32f;               // 烧蚀沿用的峰值保持占比
const sf::Color kAblationColor{255, 238, 190};       // 黄白烧蚀焰
const float kRingMaxRadius10kt_m = std::sqrt(
    kRefYield_J / (4.f * Const::PI * kCloudFluence_Jpm2));

template <std::size_t N>
const std::array<sf::Vector2f, N>& unitCircle() {
    static const auto ring = [] {
        std::array<sf::Vector2f, N> out{};
        for (std::size_t i = 0; i < N; ++i) {
            const float a = Const::TWO_PI * static_cast<float>(i)
                          / static_cast<float>(N);
            out[i] = {std::cos(a), std::sin(a)};
        }
        return out;
    }();
    return ring;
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

sf::Color blastColor(float t) {
    const float k = std::clamp(t, 0.f, 1.f);
    if (k < 0.18f) return mixColor(kPureWhite, kArcWhite, k / 0.18f);
    if (k < 0.45f) return mixColor(kArcWhite, kArcCyan, (k - 0.18f) / 0.27f);
    if (k < 0.72f) return mixColor(kArcCyan, kIceBlue, (k - 0.45f) / 0.27f);
    return mixColor(kIceBlue, kColdIndigo, (k - 0.72f) / 0.28f);
}

sf::Color withAlpha(const sf::Color& color, std::uint8_t alpha) {
    return {color.r, color.g, color.b, alpha};
}

std::uint8_t scaledAlpha(float peak, float fade) {
    return static_cast<std::uint8_t>(
        std::clamp(peak * fade * kFlashBrightnessGain, 0.f, 255.f));
}

float exposureRemain(float u, float holdFraction) {
    if (u <= holdFraction) return 1.f;
    if (u >= 1.f) return 0.f;
    return 1.f - (u - holdFraction) / (1.f - holdFraction);
}

std::uint32_t hash32(std::uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}

float random01(std::uint32_t seed, std::uint32_t lane) {
    const std::uint32_t h = hash32(seed + lane * 0x9e3779b9U);
    return static_cast<float>(h & 0x00ffffffU) / 16777215.f;
}

// 非线性径向柔光：alpha 按 (1-r²)^power 衰减，分环带连续插值。
template <std::size_t N>
void appendGlowFan(sf::VertexArray& vertices, const std::array<sf::Vector2f, N>& unit,
                   sf::Vector2f center, float radius, const sf::Color& color,
                   float peakAlpha, float power) {
    if (!(radius > 0.f) || !(peakAlpha > 0.f)) return;
    for (int band = 0; band < kGlowBands; ++band) {
        const float x0 = static_cast<float>(band) / static_cast<float>(kGlowBands);
        const float x1 = static_cast<float>(band + 1) / static_cast<float>(kGlowBands);
        const float w0 = std::pow(std::max(0.f, 1.f - x0 * x0), power);
        const float w1 = std::pow(std::max(0.f, 1.f - x1 * x1), power);
        const sf::Color c0 = withAlpha(color, scaledAlpha(peakAlpha, w0));
        const sf::Color c1 = withAlpha(color, scaledAlpha(peakAlpha, w1));
        const float r0 = radius * x0;
        const float r1 = radius * x1;
        for (std::size_t i = 0; i < N; ++i) {
            const std::size_t j = (i + 1) % N;
            const sf::Vector2f i0 = center + unit[i] * r0;
            const sf::Vector2f j0 = center + unit[j] * r0;
            const sf::Vector2f i1 = center + unit[i] * r1;
            const sf::Vector2f j1 = center + unit[j] * r1;
            vertices.append(sf::Vertex{i0, c0});
            vertices.append(sf::Vertex{i1, c1});
            vertices.append(sf::Vertex{j1, c1});
            if (band > 0) {
                vertices.append(sf::Vertex{i0, c0});
                vertices.append(sf::Vertex{j1, c1});
                vertices.append(sf::Vertex{j0, c0});
            }
        }
    }
}

void appendDiamondBand(sf::VertexArray& vertices, sf::Vector2f center,
                       float halfLength, float halfHeight,
                       const sf::Color& centerColor, const sf::Color& tipColor) {
    if (!(halfLength > 0.f) || !(halfHeight > 0.f)) return;
    const sf::Vector2f left  = center + sf::Vector2f{-halfLength, 0.f};
    const sf::Vector2f right = center + sf::Vector2f{ halfLength, 0.f};
    const sf::Vector2f top   = center + sf::Vector2f{0.f, -halfHeight};
    const sf::Vector2f bot   = center + sf::Vector2f{0.f,  halfHeight};
    vertices.append(sf::Vertex{top, centerColor});
    vertices.append(sf::Vertex{bot, centerColor});
    vertices.append(sf::Vertex{left, tipColor});
    vertices.append(sf::Vertex{top, centerColor});
    vertices.append(sf::Vertex{right, tipColor});
    vertices.append(sf::Vertex{bot, centerColor});
}

void appendStarRay(sf::VertexArray& vertices, sf::Vector2f center,
                   sf::Vector2f dir, float halfWidth, float length,
                   const sf::Color& centerColor, const sf::Color& tipColor) {
    const sf::Vector2f perp{-dir.y, dir.x};
    const sf::Vector2f sideA = center + perp * halfWidth;
    const sf::Vector2f sideB = center - perp * halfWidth;
    vertices.append(sf::Vertex{sideA, centerColor});
    vertices.append(sf::Vertex{sideB, centerColor});
    vertices.append(sf::Vertex{center + dir * length, tipColor});
}

}  // namespace

NuclearExplosionSystem& NuclearExplosionSystem::getInstance() {
    static NuclearExplosionSystem s;
    return s;
}

void NuclearExplosionSystem::trigger(sf::Vector2f worldPos, float yield_J) {
    if (!(yield_J > 0.f)) return;
    const float scale = std::sqrt(yield_J / kRefYield_J);
    const sf::Vector2f toObserver = m_observerPosition - worldPos;
    const float distance = std::sqrt(toObserver.x * toObserver.x
                                   + toObserver.y * toObserver.y);
    // 只让爆心距离与当量控制反馈；用sqrt(当量比)近似视觉/听觉强度，不作严格物理量。
    const float response = std::clamp(
        scale * kSnowRefDistance_m / std::max(distance, kSnowMinDistance_m), 0.f, 1.f);
    m_explosions.push_back({worldPos, m_observerVelocity, 0.f, scale, m_nextSeed++, response});

    const float delay = distance / kShockWaveSpeed_mps;
    const float volume = kSoundMaxVolume * response;
    if (delay <= 0.f) {
        SoundEffectPlayer::getInstance().play("nuke", volume, 1.f);
    } else {
        m_pendingSounds.push_back({delay, volume, 1.f});
    }
}

void NuclearExplosionSystem::update(float dt) {
    for (std::size_t i = 0; i < m_pendingSounds.size();) {
        PendingNukeSound& pending = m_pendingSounds[i];
        pending.remaining_s -= dt;
        if (pending.remaining_s <= 0.f) {
            const PendingNukeSound due = pending;
            pending = m_pendingSounds.back();
            m_pendingSounds.pop_back();
            SoundEffectPlayer::getInstance().play("nuke", due.volume, due.pitch);
        } else {
            ++i;
        }
    }
    ++m_frameCounter;
    for (std::size_t i = 0; i < m_explosions.size();) {
        Explosion& e = m_explosions[i];
        e.age += dt;
        if (e.age >= kLifetime_s) {
            e = m_explosions.back();
            m_explosions.pop_back();
        } else {
            ++i;
        }
    }
}

void NuclearExplosionSystem::addAblation(const BattleWorld& world,
                                         ExhaustImpingement& impingement) {
    if (m_explosions.empty()) return;
    for (Explosion& e : m_explosions) {
        if (e.age >= kAblationLifetime_s) continue;
        // 辐射烧蚀来自真实起爆点；仅首帧按当时舰体位姿生成快照。
        if (!e.ablationsCaptured) {
            e.ablationsCaptured = true;
            e.ablations.clear();
            e.ablations.reserve(world.enemies.size());
            const float yield_J = kRefYield_J * e.sizeScale * e.sizeScale;
            for (const auto& enemy : world.enemies) {
                const sf::Vector2f center = enemy.getBounds().getCenter();
                const sf::Vector2f delta = e.origin - center;
                const float d2 = delta.x * delta.x + delta.y * delta.y;
                if (d2 <= 1.f) {
                    ImpingementData invalid;
                    invalid.opacity = 0.f;
                    e.ablations.push_back(invalid);
                    continue;
                }
                const float flux = yield_J / (4.f * Const::PI * d2);
                const float sqrtFlux = std::sqrt(flux / kCloudFluence_Jpm2);
                const float toSourceLen = std::sqrt(d2);
                const sf::Vector2f toSource = delta / toSourceLen;
                const float sigma = ExhaustImpingement::calcEnemySigma(enemy, toSource);
                const float strength = std::clamp(sqrtFlux, 0.f, 1.f);
                const float plumeLength = sigma * (kRadiationTailMinScale
                                                 + kRadiationTailExtraScale * strength);
                e.ablations.push_back(ExhaustImpingement::makeRadiationAblation(
                    enemy, e.origin, impingement.maxOpacity * sqrtFlux,
                    plumeLength, kAblationColor));
            }
        }

        const float u = e.age / kAblationLifetime_s;
        const float abLin = exposureRemain(u, kAblationHold);
        if (abLin <= 0.f) continue;
        const float remain = abLin * abLin;
        auto enemy = world.enemies.begin();
        for (std::size_t i = 0; i < e.ablations.size() && enemy != world.enemies.end();
             ++i, ++enemy) {
            ImpingementData d = e.ablations[i];
            d.enemyCenter = enemy->getBounds().getCenter();
            d.opacity = std::min(d.opacity * remain, impingement.maxOpacity);
            impingement.addRadiationAblation(d);
        }
    }
}

void NuclearExplosionSystem::draw(sf::RenderTarget& target) const {
    m_vertices.clear();
    if (m_explosions.empty()) return;

    const sf::View& view = target.getView();
    const sf::Vector2f viewCenter = view.getCenter();
    const sf::Vector2f viewSize = view.getSize();
    const sf::Vector2u pix = target.getSize();
    const sf::FloatRect vp = view.getViewport();
    const float pxW = static_cast<float>(pix.x) * vp.size.x;
    if (viewSize.x <= 0.f || viewSize.y <= 0.f || pxW <= 0.f) return;
    const float px2world = viewSize.x / pxW;
    const float opticalZoomScale = std::pow(px2world, 1.f - kStarZoomResponseExponent);
    const auto& glowRing = unitCircle<kGlowSegments>();
    const auto& ring = unitCircle<kRingSegments>();

    for (const Explosion& e : m_explosions) {
        if (e.age >= kLifetime_s) continue;
        const float u = e.age / kLifetime_s;
        const sf::Vector2f c = e.origin + e.visualVelocity * e.age;
        const float maxRadius = std::max(
            kOuterBloomEnd_m * e.sizeScale,
            kFlareLength_m * e.sizeScale * opticalZoomScale);
        if (c.x + maxRadius < viewCenter.x - viewSize.x * 0.5f ||
            c.x - maxRadius > viewCenter.x + viewSize.x * 0.5f ||
            c.y + maxRadius < viewCenter.y - viewSize.y * 0.5f ||
            c.y - maxRadius > viewCenter.y + viewSize.y * 0.5f)
            continue;

        const float brightness = std::min(e.sizeScale, 1.f);
        const float hold = std::clamp(kHighlightHold * e.sizeScale, 0.f, 0.78f);
        const float lin = exposureRemain(u, hold);
        if (lin <= 0.f) continue;

        const float tailT = (u <= hold)
            ? 0.f : std::clamp((u - hold) / (1.f - hold), 0.f, 1.f);
        const float shrink = 1.f - (1.f - kFinalRadiusScale) * tailT;
        const float growT = std::clamp(e.age / kBloomExpandDuration_s, 0.f, 1.f);
        const float growLeft = 1.f - growT;
        const float expand = 1.f - growLeft * growLeft;
        const float radiusMix = e.sizeScale * shrink;

        // ── 巨大的纯白过曝核：第 1 帧最大，急剧向内收缩 ──────────────
        const float flashT = std::clamp(e.age / kWhiteFlashDuration_s, 0.f, 1.f);
        const float flashLeft = 1.f - flashT;
        const float coreR = (kWhiteCoreEndRadius_m
                           + (kWhiteCoreStartRadius_m - kWhiteCoreEndRadius_m)
                             * flashLeft * flashLeft) * radiusMix;
        const float coreFade = lin * lin * lin;
        appendGlowFan(m_vertices, glowRing, c, coreR,
                      blastColor(std::min(1.f, u * 0.55f)),
                      kCoreAlpha * brightness * coreFade, kCoreFalloffPower);

        // ── 电弧青白内晕 + 冷靛紫外晕：非线性径向衰减 ────────────────
        const float innerR = (kInnerBloomStart_m
                            + (kInnerBloomEnd_m - kInnerBloomStart_m) * expand)
                            * radiusMix;
        const float outerR = (kOuterBloomStart_m
                            + (kOuterBloomEnd_m - kOuterBloomStart_m) * expand)
                            * radiusMix;
        const float innerFade = lin * lin;
        const float outerFade = lin;
        appendGlowFan(m_vertices, glowRing, c, outerR,
                      blastColor(std::min(1.f, 0.30f + u * 0.82f)),
                      kOuterBloomAlpha * brightness * outerFade, 4.f);
        appendGlowFan(m_vertices, glowRing, c, innerR,
                      blastColor(std::min(1.f, 0.06f + u * 0.92f)),
                      kInnerBloomAlpha * brightness * innerFade, 3.f);

        // ── 横向变形镜头拉丝：极扁宽、中心白、两侧冰蓝 ─────────────────
        if (e.age < kFlareDuration_s) {
            const float flareU = e.age / kFlareDuration_s;
            const float flareLeft = 1.f - flareU;
            const float flareFade = flareLeft * flareLeft;
            const float lengthScale = 0.35f + 0.65f * flareLeft;
            const float outerLen = kFlareLength_m * e.sizeScale
                                 * opticalZoomScale * lengthScale;
            const float innerLen = outerLen * 0.72f;
            const float outerH = std::max(
                kFlareOuterHalfHeight_m * e.sizeScale * opticalZoomScale,
                kFlareMinHalfHeightPx * px2world);
            const float innerH = std::max(
                kFlareInnerHalfHeight_m * e.sizeScale * opticalZoomScale,
                kFlareMinHalfHeightPx * px2world);
            const sf::Color outerCol = blastColor(std::min(1.f, 0.30f + u * 0.9f));
            const sf::Color innerCol = blastColor(std::min(1.f, 0.03f + u * 0.7f));
            appendDiamondBand(m_vertices, c, outerLen, outerH,
                              withAlpha(outerCol,
                                  scaledAlpha(kFlareOuterAlpha * brightness, flareFade)),
                              withAlpha(outerCol, 0));
            appendDiamondBand(m_vertices, c, innerLen, innerH,
                              withAlpha(innerCol,
                                  scaledAlpha(kFlareInnerAlpha * brightness, flareFade)),
                              withAlpha(innerCol, 0));
        }

        // ── 四向星芒：固定屏幕轴，根部粗、迅速收尖透明 ───────────────
        if (e.age < kStarDuration_s) {
            const float starU = e.age / kStarDuration_s;
            const float starLeft = 1.f - starU;
            const float starFade = starLeft * starLeft;
            const float growT = std::clamp(e.age / kBloomExpandDuration_s, 0.f, 1.f);
            const float growLeft = 1.f - growT;
            const float ease = 1.f - growLeft * growLeft * growLeft;
            const float arm = (kStarArmStart_m
                             + (kStarArmEnd_m - kStarArmStart_m) * ease)
                             * e.sizeScale * opticalZoomScale;
            const float halfW = std::max(
                kStarHalfWidth_m * e.sizeScale * opticalZoomScale,
                kStarMinHalfWidthPx * px2world);
            const sf::Color starColor = blastColor(std::min(1.f, 0.08f + u));
            const sf::Color centerColor = withAlpha(starColor,
                scaledAlpha(kStarAlpha * brightness, starFade));
            const sf::Color tipColor = withAlpha(starColor, 0);
            const sf::Vector2f axisA{1.f, 0.f};
            const sf::Vector2f axisB{0.f, 1.f};
            appendStarRay(m_vertices, c,  axisA, halfW, arm, centerColor, tipColor);
            appendStarRay(m_vertices, c, -axisA, halfW, arm, centerColor, tipColor);
            appendStarRay(m_vertices, c,  axisB, halfW, arm, centerColor, tipColor);
            appendStarRay(m_vertices, c, -axisB, halfW, arm, centerColor, tipColor);
        }

        // ── 极细破碎脉冲环：高速向外扩到 10MJ/m² 辐射边界 ────────────
        if (e.age < kRingDuration_s) {
            const float ringU = e.age / kRingDuration_s;
            const float ringLeft = 1.f - ringU;
            const float fade = ringLeft * ringLeft;
            const float ringMax = kRingMaxRadius10kt_m * e.sizeScale;
            const float expand = 1.f - ringLeft * ringLeft;
            const float midR = ringMax * (kRingStartFraction
                              + (1.f - kRingStartFraction) * expand);
            const float halfT = std::max(kRingHalfWidthPx * px2world, 1e-4f);
            const float innerR = std::max(0.f, midR - halfT);
            const float outerR = midR + halfT;
            const sf::Color ringColor = blastColor(std::min(1.f, 0.12f + ringU * 0.58f));
            for (int i = 0; i < kRingSegments; ++i) {
                const float segRnd = random01(e.seed, 9000u + static_cast<std::uint32_t>(i));
                if (segRnd < kRingGapFraction) continue;
                const float segMul = 0.45f + 0.55f * random01(
                    e.seed, 10000u + static_cast<std::uint32_t>(i));
                const std::uint8_t a = scaledAlpha(kRingAlpha * brightness * segMul, fade);
                if (a == 0) continue;
                const sf::Color col = withAlpha(ringColor, a);
                const int j = (i + 1) % kRingSegments;
                const sf::Vector2f aIn  = c + ring[i] * innerR;
                const sf::Vector2f bIn  = c + ring[j] * innerR;
                const sf::Vector2f aOut = c + ring[i] * outerR;
                const sf::Vector2f bOut = c + ring[j] * outerR;
                m_vertices.append(sf::Vertex{aIn, col});
                m_vertices.append(sf::Vertex{bIn, col});
                m_vertices.append(sf::Vertex{bOut, col});
                m_vertices.append(sf::Vertex{aIn, col});
                m_vertices.append(sf::Vertex{bOut, col});
                m_vertices.append(sf::Vertex{aOut, col});
            }
        }
    }

    if (m_vertices.getVertexCount() == 0) return;
    sf::RenderStates states;
    states.blendMode = sf::BlendAdd;
    target.draw(m_vertices, states);
}

void NuclearExplosionSystem::drawSensorSnow(sf::RenderTarget& target) const {
    m_snowPoints.clear();
    m_snowQuads.clear();
    if (m_explosions.empty()) return;

    const sf::Vector2u ws = target.getSize();
    if (ws.x == 0 || ws.y == 0) return;
    const float w = static_cast<float>(ws.x);
    const float h = static_cast<float>(ws.y);

    int total = 0;
    for (const Explosion& e : m_explosions) {
        if (e.age >= kSnowDuration_s) continue;
        const float left = 1.f - e.age / kSnowDuration_s;
        const int count = std::min(kSnowPerExplosion,
            static_cast<int>(std::lround(kSnowPerExplosion * e.sensorNoise)));
        const float fade = (0.35f + 0.65f * left) * e.sensorNoise;
        for (int i = 0; i < count && total < kSnowMaxCount; ++i, ++total) {
            const std::uint32_t lane = static_cast<std::uint32_t>(i * 5);
            const std::uint32_t salt = hash32(e.seed * 0x85ebca6bU
                                            + m_frameCounter * 0x9e3779b9U);
            const float rx = random01(salt, lane);
            const float ry = random01(salt, lane + 1);
            const float ra = random01(salt, lane + 2);
            const float big = random01(salt, lane + 3);
            const float cyan = random01(salt, lane + 4);
            const float x = rx * w;
            const float y = ry * h;
            const sf::Color base = (cyan < 0.28f) ? kArcCyan : sf::Color(235, 250, 255);
            const std::uint8_t a = static_cast<std::uint8_t>(
                std::clamp((120.f + 135.f * ra) * fade, 0.f, 255.f));
            const sf::Color col = withAlpha(base, a);
            if (big < 0.24f) {
                const float s = 1.f;   // 2x2 px 方块
                const sf::Vector2f p0{x - s, y - s}, p1{x + s, y - s};
                const sf::Vector2f p2{x - s, y + s}, p3{x + s, y + s};
                m_snowQuads.append(sf::Vertex{p0, col});
                m_snowQuads.append(sf::Vertex{p1, col});
                m_snowQuads.append(sf::Vertex{p2, col});
                m_snowQuads.append(sf::Vertex{p1, col});
                m_snowQuads.append(sf::Vertex{p3, col});
                m_snowQuads.append(sf::Vertex{p2, col});
            } else {
                m_snowPoints.append(sf::Vertex{sf::Vector2f{x, y}, col});
            }
        }
    }

    if (m_snowPoints.getVertexCount() == 0 && m_snowQuads.getVertexCount() == 0) return;
    sf::RenderStates states;
    states.blendMode = sf::BlendAdd;
    if (m_snowPoints.getVertexCount() > 0) target.draw(m_snowPoints, states);
    if (m_snowQuads.getVertexCount() > 0) target.draw(m_snowQuads, states);
}

void NuclearExplosionSystem::clear() {
    m_explosions.clear();
    m_pendingSounds.clear();
    m_vertices.clear();
    m_snowPoints.clear();
    m_snowQuads.clear();
    m_nextSeed = 1;
    m_frameCounter = 0;
}
