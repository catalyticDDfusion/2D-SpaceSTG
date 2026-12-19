#include "ShipRenderer.h"
#include "ShipPalette.h"
#include "../system/armor/ArmorSystem.h"
#include "../contract/Material.h"
#include <SFML/Graphics.hpp>
#include <cmath>
#include <algorithm>
#include <vector>

// ============================================================
// ShipRenderer — 舰船程序化渲染(实现)
// ============================================================

namespace {

constexpr float BAND_MIN_PX = 1.5f;        // 甲带最小总带宽 (px) — 薄甲/远距仍可读的 1.5px 下限
constexpr int   SAMP        = 48;          // 体积填充 y 采样数
// 颜色全部取自 ShipPalette（统一配色单一真源）。填充不透明（alpha=255）。

// 主视图与小窗同一帧会多次调用本渲染器；临时几何和查找表随线程复用，避免逐舰堆分配。
struct ShipRenderScratch {
    sf::VertexArray volume{sf::PrimitiveType::Triangles};
    sf::VertexArray barrels{sf::PrimitiveType::Triangles};
    sf::VertexArray moduleFills{sf::PrimitiveType::Triangles};
    sf::VertexArray bands{sf::PrimitiveType::Triangles};
    std::vector<char> layerHighlight;
    std::vector<char> moduleHighlight;
    std::vector<sf::Vector2f> layerCentroid;
    std::vector<sf::Vector2f> moduleCentroid;
    std::vector<int> layerSamples;
    std::vector<int> moduleSamples;
    std::vector<char> fillHighlight;
    std::vector<sf::Vector2f> modulePolygon;
};

ShipRenderScratch& shipRenderScratch() {
    thread_local ShipRenderScratch scratch;
    return scratch;
}

uint8_t toU8(float v) {
    return static_cast<uint8_t>(std::clamp(v, 0.f, 255.f));
}

sf::Color materialColor(const Material* m) {
    if (m == &Materials::STEEL)    return ShipPalette::steel;
    if (m == &Materials::TUNGSTEN) return ShipPalette::tungsten;
    if (m == &Materials::ALUMINUM) return ShipPalette::aluminum;
    if (m == &Materials::TITANIUM) return ShipPalette::titanium;
    if (m == &Materials::CC_COMPOSITE) return ShipPalette::ccComposite;
    if (m == &Materials::UHMWPE)   return ShipPalette::uhmwpe;
    return ShipPalette::materialFallback;
}

sf::Color highlightTint(const sf::Color& base) {
    constexpr float kMix = 0.62f;              // 高亮占比(黄绿为主,仍透出材质色)
    const sf::Color lime = ShipRenderer::highlightColor();
    return sf::Color(toU8(base.r * (1.f - kMix) + lime.r * kMix),
                     toU8(base.g * (1.f - kMix) + lime.g * kMix),
                     toU8(base.b * (1.f - kMix) + lime.b * kMix));
}

sf::Color moduleColor(const ArmorSystem& armor, int moduleId) {
    const auto* def = armor.GetModuleDef(moduleId);
    return def ? def->color : ShipPalette::moduleFallback;
}

sf::Color shadeDamage(const sf::Color& base, float remainingFrac, bool burn) {
    // 1.25 斜率: 轻伤即开始泛红, 重伤接近满红; 烧灼红橙 (ShipPalette::burn)
    float t = std::clamp((1.f - remainingFrac) * 1.25f, 0.f, 1.f) * 0.9f;
    if (burn) t = std::max(t, 0.9f);
    float r = base.r * (1.f - t) + ShipPalette::burn.r * t;
    float g = base.g * (1.f - t) + ShipPalette::burn.g * t;
    float b = base.b * (1.f - t) + ShipPalette::burn.b * t;
    return sf::Color(toU8(r), toU8(g), toU8(b));
}

sf::Color shadeDamageSchematic(float remainingFrac) {
    const float t = std::clamp((1.f - remainingFrac) * 1.25f, 0.f, 1.f) * 0.9f;
    const auto& pal = ShipPalette::damageSchematic;
    const sf::Color& a = (t < 0.5f) ? pal.plateOk  : pal.plateMid;
    const sf::Color& b = (t < 0.5f) ? pal.plateMid : pal.plateDead;
    const float u = (t < 0.5f) ? (t * 2.f) : (t * 2.f - 1.f);
    return sf::Color(toU8(a.r + (b.r - a.r) * u),
                     toU8(a.g + (b.g - a.g) * u),
                     toU8(a.b + (b.b - a.b) * u));
}

void emitQuad(sf::VertexArray& va,
              const sf::Vector2f& a0, const sf::Vector2f& a1,
              const sf::Vector2f& b1, const sf::Vector2f& b0,
              const sf::Color& c) {
    va.append(sf::Vertex{a0, c});
    va.append(sf::Vertex{a1, c});
    va.append(sf::Vertex{b1, c});
    va.append(sf::Vertex{a0, c});
    va.append(sf::Vertex{b1, c});
    va.append(sf::Vertex{b0, c});
}

// ============================================================
// 甲带 — 每块板独立成带
// ============================================================

static sf::Vector2f norm2(const sf::Vector2f& v) {
    float l = std::sqrt(v.x * v.x + v.y * v.y);
    return (l > 1e-9f) ? sf::Vector2f(v.x / l, v.y / l) : sf::Vector2f(0.f, 1.f);
}

void buildRibbons(sf::VertexArray& va, const ArmorSystem& armor, float pxPerMeter,
                  const std::vector<int>& highlightLayers,
                  const std::vector<int>& highlightModules,
                  bool wreck, ShipRenderStyle style,
                  const std::vector<sf::Color>* plateFlash) {
    const auto& plates = armor.GetPlates();
    const bool schematic = (style == ShipRenderStyle::DamageSchematic);

    // 高亮查找表
    ShipRenderScratch& scratch = shipRenderScratch();
    const int layerCount = armor.GetLayerCount();
    std::vector<char>& hl = scratch.layerHighlight;
    hl.assign(layerCount, 0);
    for (int L : highlightLayers)
        if (L >= 0 && L < layerCount) hl[L] = 1;
    const int moduleCount = armor.GetModuleCount();
    std::vector<char>& hm = scratch.moduleHighlight;
    hm.assign(moduleCount, 0);
    for (int M : highlightModules)
        if (M >= 0 && M < moduleCount) hm[M] = 1;

    // 层质心 / 模块质心: 一次遍历求和, 板内 O(1) 判外侧。
    // (侧板 +n 朝内、封口板 +n 朝外, 统一用质心侧向定外; 凸轮廓正确)
    std::vector<sf::Vector2f>& layerC = scratch.layerCentroid;
    std::vector<sf::Vector2f>& modC = scratch.moduleCentroid;
    layerC.assign(layerCount, sf::Vector2f{0.f, 0.f});
    modC.assign(moduleCount, sf::Vector2f{0.f, 0.f});
    std::vector<int>& layerN = scratch.layerSamples;
    std::vector<int>& modN = scratch.moduleSamples;
    layerN.assign(layerCount, 0);
    modN.assign(moduleCount, 0);
    for (const auto& p : plates) {
        if (p.moduleId >= 0 && p.moduleId < moduleCount) {
            modC[p.moduleId] += p.localA + p.localB;
            modN[p.moduleId] += 2;
        } else if (p.layerId >= 0 && p.layerId < layerCount) {
            layerC[p.layerId] += p.localA + p.localB;
            layerN[p.layerId] += 2;
        }
    }
    for (int i = 0; i < layerCount; ++i)  if (layerN[i]) layerC[i] /= static_cast<float>(layerN[i]);
    for (int i = 0; i < moduleCount; ++i) if (modN[i])   modC[i]  /= static_cast<float>(modN[i]);

    for (int i = 0; i < static_cast<int>(plates.size()); ++i) {
        const ArmorPlate& p = plates[i];
        if (p.length <= 1e-6f) continue;
        if (p.IsDestroyed()) continue;   // ★ 甲片整体摧毁(>75%块) → 整板不绘 (alpha=0, 露出底层填充)

        // 单位法线 (+n = 声明方向法线) 与 指向船内/模块内部的法线
        sf::Vector2f n = norm2(sf::Vector2f(p.localB.y - p.localA.y,
                                            p.localA.x - p.localB.x));
        const sf::Vector2f centroid =
            (p.moduleId >= 0 && p.moduleId < moduleCount) ? modC[p.moduleId]
          : (p.layerId   >= 0 && p.layerId   < layerCount) ? layerC[p.layerId]
                                                           : sf::Vector2f(0.f, 0.f);
        sf::Vector2f mid = (p.localA + p.localB) * 0.5f;
        const bool nOutward = ((mid.x - centroid.x) * n.x + (mid.y - centroid.y) * n.y) > 0.f;
        const sf::Vector2f nIn = nOutward ? -n : n;   // 指向内部 → 带宽全压向船内

        // 带宽: 厚度×缩放物理真实, 1.5px 下限; 外缘=甲板线段本身
        const float totalW = std::max(BAND_MIN_PX, p.originalThickness_m * pxPerMeter) / pxPerMeter;

        // 基色 + 高亮 (外壳按层、模块按 moduleId)
        // ★ 示意图一律从"完好绿"起步 —— 甲带只表达【甲片剩余厚度】, 模块功能态由填充表达
        sf::Color colBase = schematic ? ShipPalette::damageSchematic.plateOk
            : ((p.moduleId >= 0) ? moduleColor(armor, p.moduleId) : materialColor(p.material));
        if (p.moduleId < 0 && p.layerId >= 0 && p.layerId < layerCount && hl[p.layerId])
            colBase = highlightTint(colBase);        // 外壳层高亮
        else if (p.moduleId >= 0 && p.moduleId < moduleCount && hm[p.moduleId])
            colBase = highlightTint(colBase);        // 模块高亮
        // ★ 残骸：不再因"模块被标记为毁"而变红 —— 与模块填充同一口径（见 buildModuleFills）。
        const bool burn = p.IsDestroyed()
                       || (!wreck && p.moduleId >= 0 && armor.IsModuleDestroyed(p.moduleId));
        const bool flashed = schematic && plateFlash
                          && static_cast<std::size_t>(i) < plateFlash->size()
                          && (*plateFlash)[static_cast<std::size_t>(i)].a > 0;
        const sf::Color flashColor = flashed
            ? (*plateFlash)[static_cast<std::size_t>(i)] : sf::Color::Transparent;
        if (flashed) colBase = flashColor;
        if (p.blocks.empty() || p.blockWidth_m <= 0.f) {
            emitQuad(va, p.localA, p.localA + nIn * totalW,
                        p.localB + nIn * totalW, p.localB, colBase);
            continue;
        }

        // 按块切段 → 连续存活块合并成 run → 每 run 一个四边形。
        const int nb = static_cast<int>(p.blocks.size());
        int runStart = -1;                 // run 内首个块 (含)
        float runRem = 0.f;                // run 内剩余厚度和
        auto flush = [&](int end) {        // [runStart, end) 块发射一个 quad
            if (runStart < 0) return;
            const float s0 = runStart * p.blockWidth_m;
            const float s1 = (end >= nb) ? p.length : end * p.blockWidth_m;  // 末块截断到板长
            const int  cnt = end - runStart;
            const float rem = (cnt > 0 && p.originalThickness_m > 1e-6f)
                              ? runRem / (cnt * p.originalThickness_m) : 1.f;
            const sf::Vector2f a = p.localA + (p.localB - p.localA) * (s0 / p.length);
            const sf::Vector2f b = p.localA + (p.localB - p.localA) * (s1 / p.length);
            emitQuad(va, a, a + nIn * totalW, b + nIn * totalW, b,
                     flashed ? flashColor
                             : (schematic ? shadeDamageSchematic(rem)
                                          : shadeDamage(colBase, rem, burn)));
            runStart = -1; runRem = 0.f;
        };
        for (int k = 0; k < nb; ++k) {
            if (p.blocks[k].destroyed) { flush(k); continue; }   // 块毁 → 缺口
            if (runStart < 0) runStart = k;
            runRem += std::max(0.f, p.blocks[k].remaining_m(p.originalThickness_m));
        }
        flush(nb);
    }
}

bool rebuildModulePolygon(const ArmorSystem& armor, int moduleId,
                          std::vector<sf::Vector2f>& out, bool attachment = false) {
    out.clear();
    const auto& plates = armor.GetPlates();

    // 连续去重:BuildModules 的 verts 按顺序连边,localA 首尾相接
    for (const auto& p : plates) {
        if (p.moduleId != moduleId || p.attachment != attachment) continue;
        if (out.empty() || p.localA != out.back()) out.push_back(p.localA);
    }

    if (out.size() < 3) {
        std::vector<sf::Vector2f> pts;
        for (const auto& p : plates) {
            if (p.moduleId == moduleId && p.attachment == attachment) {
                pts.push_back(p.localA);
                pts.push_back(p.localB);
            }
        }
        std::vector<sf::Vector2f> uniq;
        for (const auto& v : pts) {
            bool dup = false;
            for (const auto& u : uniq)
                if (std::abs(u.x - v.x) < 1e-4f && std::abs(u.y - v.y) < 1e-4f) { dup = true; break; }
            if (!dup) uniq.push_back(v);
        }
        if (uniq.size() < 3) return false;
        sf::Vector2f c(0.f, 0.f);
        for (const auto& u : uniq) c += u;
        c /= static_cast<float>(uniq.size());
        std::sort(uniq.begin(), uniq.end(),
            [c](const sf::Vector2f& a, const sf::Vector2f& b) {
                return std::atan2(a.y - c.y, a.x - c.x) < std::atan2(b.y - c.y, b.x - c.x);
            });
        out = std::move(uniq);
    }

    // 面积检查(鞋带公式),退化跳过
    float area2 = 0.f;
    for (size_t i = 0; i < out.size(); ++i) {
        const auto& a = out[i];
        const auto& b = out[(i + 1) % out.size()];
        area2 += a.x * b.y - b.x * a.y;
    }
    return std::abs(area2) > 1e-6f;
}

void buildModuleFills(sf::VertexArray& va, const ArmorSystem& armor,
                      const std::vector<int>& highlightModules, bool wreck,
                      ShipRenderStyle style) {
    const bool schematic = (style == ShipRenderStyle::DamageSchematic);
    const int moduleCount = armor.GetModuleCount();
    ShipRenderScratch& scratch = shipRenderScratch();
    std::vector<char>& hm = scratch.fillHighlight;
    hm.assign(moduleCount, 0);
    for (int M : highlightModules)
        if (M >= 0 && M < moduleCount) hm[M] = 1;
    std::vector<sf::Vector2f>& poly = scratch.modulePolygon;
    for (int m = 0; m < moduleCount; ++m) {
        const auto* def = armor.GetModuleDef(m);
        // 统一底色 —— 与甲带区分开：示意图用"存活绿"，否则深灰
        sf::Color col = schematic ? ShipPalette::damageSchematic.moduleOk
                                  : ShipPalette::moduleFill;
        if (m < moduleCount && hm[m]) col = highlightTint(col);   // 选中模块 → 黄绿提亮（换色，复用填充）
        float k = 1.f;
        // ★ 残骸：Realistic 下跳过健康度配色 → 模块填充恢复原色（不加烧毁红、不压暗）；
        //   ★ 示意图【不走这条豁免】—— 标出"哪破了"就是它的全部意义。
        if (def && (schematic || !wreck)) {
            switch (def->health) {
                case ModuleHealth::DAMAGED:   k = 0.55f; break;
                case ModuleHealth::DESTROYED:
                    if (schematic) {
                        col = ShipPalette::damageSchematic.moduleDead;   // 纯红：不混烧灼、不压暗
                    } else {
                        col = sf::Color(toU8(col.r * 0.45f + ShipPalette::burn.r * 0.55f),
                                        toU8(col.g * 0.45f + ShipPalette::burn.g * 0.55f),
                                        toU8(col.b * 0.45f + ShipPalette::burn.b * 0.55f));
                        k = 0.5f;
                    }
                    break;
                default: break;
            }
        }
        sf::Color cc(toU8(col.r * k), toU8(col.g * k), toU8(col.b * k), 255);

        // 本体与附带结构是同一 moduleId 的两个闭合环，分别填充。
        for (int pass = 0; pass < 2; ++pass) {
            if (!rebuildModulePolygon(armor, m, poly, pass == 1)) continue;
            sf::Vector2f c(0.f, 0.f);
            for (const auto& v : poly) c += v;
            c /= static_cast<float>(poly.size());
            for (size_t i = 0; i < poly.size(); ++i) {
                const auto& a = poly[i];
                const auto& b = poly[(i + 1) % poly.size()];
                va.append(sf::Vertex{a, cc});
                va.append(sf::Vertex{b, cc});
                va.append(sf::Vertex{c, cc});
            }
        }
    }
}

int selectEnvelopeLayer(const ArmorSystem& armor) {
    int best = -1;
    float bestSpan = 0.f, bestW = 0.f;
    for (int L = 0; L < armor.GetLayerCount(); ++L) {
        float ymin = 1e30f, ymax = -1e30f, wsum = 0.f;
        int cnt = 0;
        for (const auto& p : armor.GetPlates()) {
            if (p.moduleId != -1 || p.layerId != L) continue;
            ymin = std::min(ymin, std::min(p.localA.y, p.localB.y));
            ymax = std::max(ymax, std::max(p.localA.y, p.localB.y));
            wsum += std::abs(p.localA.x) + std::abs(p.localB.x);
            cnt += 2;
        }
        if (cnt == 0) continue;
        float span = ymax - ymin;
        float wavg = wsum / cnt;
        if (span > bestSpan || (span == bestSpan && wavg > bestW)) {
            bestSpan = span; bestW = wavg; best = L;
        }
    }
    return best;
}

void buildVolumeFill(sf::VertexArray& va, const ArmorSystem& armor) {
    // ── 独立轮廓填充：编辑器节点组每条边 + 中线镜像 → 等腰梯形，所有梯形求并 ──
    const HullOutline& outline = armor.GetOuterOutline();
    if (!outline.edges.empty()) {
        int tot = 0, dead = 0;
        const int outer = armor.GetOuterLayer();
        for (const auto& p : armor.GetPlates())
            if (p.moduleId == -1 && p.layerId == outer)
                for (const auto& b : p.blocks) { ++tot; if (b.destroyed) ++dead; }
        const float k = 1.f - 0.6f * (tot > 0 ? static_cast<float>(dead) / tot : 0.f);
        const sf::Color fillCol(toU8(ShipPalette::hullFill.r * k),
                                toU8(ShipPalette::hullFill.g * k),
                                toU8(ShipPalette::hullFill.b * k), 255);
        for (const auto& e : outline.edges) {
            const sf::Vector2f a = e.a, b = e.b;
            if (a.x == 0.f && b.x == 0.f) continue;   // 中线竖片：镜像退化
            if (a.x * b.x < 0.f) continue;            // 跨中线：镜像自重叠
            if (a.y == b.y) continue;                 // 水平片：梯形面积为零
            const sf::Vector2f am{-a.x, a.y}, bm{-b.x, b.y};
            va.append(sf::Vertex{a, fillCol});
            va.append(sf::Vertex{b, fillCol});
            va.append(sf::Vertex{bm, fillCol});
            va.append(sf::Vertex{a, fillCol});
            va.append(sf::Vertex{bm, fillCol});
            va.append(sf::Vertex{am, fillCol});
        }
        return;
    }

    std::vector<const ArmorPlate*> lps;
    auto gather = [&](int L) {
        lps.clear();
        if (L < 0 || L >= armor.GetLayerCount()) return;
        for (const auto& p : armor.GetPlates())
            if (p.moduleId == -1 && p.layerId == L) lps.push_back(&p);
    };

    gather(armor.GetOuterLayer());
    if (lps.empty()) {
        const int layer = selectEnvelopeLayer(armor);
        if (layer < 0) return;
        gather(layer);
    }
    if (lps.empty()) return;

    float y0 = 1e30f, y1 = -1e30f;
    for (const auto* p : lps) {
        y0 = std::min(y0, std::min(p->localA.y, p->localB.y));
        y1 = std::max(y1, std::max(p->localA.y, p->localB.y));
    }
    if (y1 - y0 < 1e-6f) return;

    int tot = 0, dead = 0;
    for (const auto* p : lps)
        for (const auto& b : p->blocks) { ++tot; if (b.destroyed) ++dead; }
    float outerRatio = tot > 0 ? static_cast<float>(dead) / tot : 0.f;
    const float k = 1.f - 0.6f * outerRatio;
    // ★ 背景配色【不受渲染意图影响】：示意图里体积填充照旧（见 ShipRenderStyle 注释）。
    sf::Color fillCol(toU8(ShipPalette::hullFill.r * k),
                      toU8(ShipPalette::hullFill.g * k),
                      toU8(ShipPalette::hullFill.b * k), 255);

    sf::Vector2f prevL, prevR;
    bool hasPrev = false;
    for (int i = 0; i <= SAMP; ++i) {
        float y = y0 + (y1 - y0) * i / SAMP;
        float minX = 1e30f, maxX = -1e30f;
        for (const auto* p : lps) {
            float ya = std::min(p->localA.y, p->localB.y);
            float yb = std::max(p->localA.y, p->localB.y);
            if (y < ya || y > yb) continue;
            float t = (yb > ya) ? (y - ya) / (yb - ya) : 0.f;
            float x = (p->localA.y <= p->localB.y)
                      ? p->localA.x + t * (p->localB.x - p->localA.x)
                      : p->localB.x + t * (p->localA.x - p->localB.x);
            minX = std::min(minX, x);
            maxX = std::max(maxX, x);
        }
        if (minX > maxX) { hasPrev = false; continue; }   // 该 y 无覆盖 → 断
        sf::Vector2f L(minX, y), R(maxX, y);
        if (hasPrev) emitQuad(va, prevL, prevR, R, L, fillCol);
        prevL = L; prevR = R; hasPrev = true;
    }
}

// ============================================================
// 炮管 — 纯视觉迷你模块 (无碰撞)
// 矩形: 根部 root 沿 dir 伸出 length_m, 半宽 halfWidth_m; 根部枢转。
// centered: root 是矩形几何中心 → 前后各 length_m/2（斜发）。
// 填充 = moduleFill (模块内部同色); 轮廓 = 模块配色 4 条薄带 (1.5px 下限, 同模块视觉)。
// ============================================================
void buildBarrels(sf::VertexArray& va, const ArmorSystem& armor,
                  const std::vector<BarrelRenderInfo>& barrels,
                  float pxPerMeter, ShipRenderStyle style) {
    const bool schematic = (style == ShipRenderStyle::DamageSchematic);
    const float outlineW = BAND_MIN_PX / pxPerMeter;   // 1.5px 轮廓带宽 (物理单位)
    const float w2 = outlineW * 0.5f;
    for (const auto& b : barrels) {
        if (!b.alive) continue;
        if (b.length_m <= 1e-4f || b.halfWidth_m <= 0.f) continue;
        if (b.moduleId >= 0 && armor.IsModuleDestroyed(b.moduleId)) continue;

        sf::Vector2f dir = norm2(b.dir);
        const sf::Vector2f n(-dir.y, dir.x);
        const sf::Vector2f root  = b.centered ? b.root - dir * (b.length_m * 0.5f) : b.root;
        const sf::Vector2f tip   = root + dir * b.length_m;
        const sf::Vector2f rootA = root + n * b.halfWidth_m;
        const sf::Vector2f rootB = root - n * b.halfWidth_m;
        const sf::Vector2f tipA  = tip   + n * b.halfWidth_m;
        const sf::Vector2f tipB  = tip   - n * b.halfWidth_m;

        emitQuad(va, rootA, tipA, tipB, rootB,
                 schematic ? ShipPalette::damageSchematic.moduleOk : ShipPalette::moduleFill);

        // 轮廓 4 条薄带 (模块配色; 同模块 1.5px 视觉)
        const sf::Color col = schematic ? ShipPalette::damageSchematic.plateOk
                                        : moduleColor(armor, b.moduleId);
        const sf::Vector2f nw = n * w2;
        const sf::Vector2f dw = dir * w2;
        emitQuad(va, rootA - nw, tipA - nw, tipA + nw, rootA + nw, col);   // 上长边
        emitQuad(va, rootB - nw, tipB - nw, tipB + nw, rootB + nw, col);   // 下长边
        emitQuad(va, rootB - dw, rootA - dw, rootA + dw, rootB + dw, col); // 封底(根部)
        emitQuad(va, tipB - dw, tipA - dw, tipA + dw, tipB + dw, col);     // 炮口(tip)
    }
}

}  // namespace

namespace ShipRenderer {

sf::Color highlightColor() { return ShipPalette::highlight; }

void draw(sf::RenderTarget& target, const ArmorSystem& armor,
          const std::vector<int>& highlightLayers,
          const std::vector<int>& highlightModules,
          const std::vector<BarrelRenderInfo>& barrels,
          bool wreck, ShipRenderStyle style, const std::vector<sf::Color>* plateFlash) {
    // 世界→像素比例(不依赖 getTransform,避免 viewport 语义坑)
    const auto& view = target.getView();
    float pxPerMeter = (static_cast<float>(target.getSize().x) * view.getViewport().size.x)
                       / view.getSize().x;
    if (!(pxPerMeter > 0.f) || pxPerMeter > 1e6f) pxPerMeter = 1.f;

    ShipRenderScratch& scratch = shipRenderScratch();
    sf::VertexArray& vol = scratch.volume;          // 体积填充 (最底)
    sf::VertexArray& barrelVA = scratch.barrels;    // 炮管/发射架 (体积之上, 模块之下)
    sf::VertexArray& modFills = scratch.moduleFills;// 模块填充 (盖住炮管根部)
    sf::VertexArray& bands = scratch.bands;         // 甲带 (轮廓最上)
    vol.clear();
    barrelVA.clear();
    modFills.clear();
    bands.clear();

    buildVolumeFill(vol, armor);            // 背景配色照旧（不受 style 影响）
    buildBarrels(barrelVA, armor, barrels, pxPerMeter, style);
    buildModuleFills(modFills, armor, highlightModules, wreck, style);
    buildRibbons(bands, armor, pxPerMeter, highlightLayers, highlightModules, wreck, style,
                 plateFlash);

    // ★ 本地 → 世界交给 model-view 矩阵：每颗只建一次 Transform。
    const sf::Transform xf = armor.getTransform();

    target.draw(vol,      xf);
    target.draw(barrelVA);
    target.draw(modFills, xf);
    target.draw(bands,    xf);
}

}  // namespace ShipRenderer
