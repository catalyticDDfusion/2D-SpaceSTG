#include "ShipRenderer.h"
#include "../system/armor/ArmorSystem.h"
#include "../system/armor/Material.h"
#include <SFML/Graphics.hpp>
#include <cmath>
#include <algorithm>
#include <vector>

// ============================================================
// ShipRenderer — 舰船程序化渲染(实现)
// ============================================================

namespace {

// ── 视觉常量 ──
constexpr int   N_SEG       = 16;          // 每甲片视觉分段数(玩家/敌舰统一)
constexpr float BAND_MIN_PX = 1.5f;        // 甲带最小总带宽 (px) — 薄甲下限 (≈1px 视觉)
constexpr float BAND_MAX_PX = 12.0f;       // 甲带最大总带宽 (px) — 仅防远距荒谬, 不吞配置改动
constexpr float BAND_GAIN_PXM = 25.f;      // 原始厚度(米) → 带宽(px) 增益 (主甲 0.1m ≈ 2.5px)
constexpr int   SAMP        = 48;          // 体积填充 y 采样数
constexpr sf::Color FILL_RGB(14, 20, 28);  // 体积填充色(近黑深钢蓝)
constexpr float FILL_ALPHA  = 0.85f;       // 体积填充基准 alpha
constexpr float MODULE_FILL_ALPHA = 0.1f;  // 模块填充 alpha(试验值)

// 线框开关:必须在本匿名命名空间(每 TU 一份会不同步)。
bool g_wireframe = false;

// ── 颜色辅助 ──
uint8_t toU8(float v) {
    return static_cast<uint8_t>(std::clamp(v, 0.f, 255.f));
}

// 材料 → 基色(指针比较;Materials::* 为 inline constexpr,跨 TU 同址)
sf::Color materialColor(const Material* m) {
    if (m == &Materials::STEEL)    return sf::Color(132, 141, 158);  // 冷钢蓝灰
    if (m == &Materials::TUNGSTEN) return sf::Color( 96, 100, 118);  // 深蓝灰
    if (m == &Materials::ALUMINUM) return sf::Color(186, 192, 204);  // 亮银
    if (m == &Materials::TITANIUM) return sf::Color(176, 166, 150);  // 暖钛灰
    return sf::Color(150, 150, 160);
}

// 反射层高光:仅 hull 板(模块板 layerId 不可靠,ArmorSystem.cpp:99 设成最后一层)。
sf::Color hullLayerTint(const ArmorSystem& armor, const ArmorPlate& p) {
    sf::Color c = materialColor(p.material);
    if (p.moduleId < 0 && p.layerId >= 0 && p.layerId < armor.GetLayerCount()
        && armor.GetLayer(p.layerId).reflective) {
        c.r = toU8(c.r * 1.15f + 12.f);
        c.g = toU8(c.g * 1.15f +  4.f);
        c.b = toU8(c.b * 1.15f + 12.f);
    }
    return c;
}

// 模块 → 基色(GetModuleDef 空 → 回退中性灰)
sf::Color moduleColor(const ArmorSystem& armor, int moduleId) {
    const auto* def = armor.GetModuleDef(moduleId);
    return def ? def->color : sf::Color(150, 150, 160);
}

// 损伤配色: 剩余越薄越红橙 (取代旧的黑焦痕)。
//   remainingFrac ∈ [0,1] 段内平均剩余比例; burn = 板死/模块死 → 红顶。
sf::Color shadeDamage(const sf::Color& base, float remainingFrac, bool burn) {
    // 1.25 斜率: 轻伤即开始泛红, 重伤接近满红; 烧灼红橙 (255,80,40)
    float t = std::clamp((1.f - remainingFrac) * 1.25f, 0.f, 1.f) * 0.9f;
    if (burn) t = std::max(t, 0.9f);
    float r = base.r * (1.f - t) + 255.f * t;
    float g = base.g * (1.f - t) +  80.f * t;
    float b = base.b * (1.f - t) +  40.f * t;
    return sf::Color(toU8(r), toU8(g), toU8(b));
}

// ── 几何辅助 ──
// 四边形 a0→a1→b1→b0 拆两三角(Triangles,SFML 无背面剔除,绕向无关)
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
// 甲带 — 折线外边框 (名义宽度 + 颜色损伤)
// 按 (layerId, moduleId) 分组 → 组内排成环 → 环上采样:
//   带宽由原始厚度决定 (屏幕恒定饱和), 对称, 不随损伤变化;
//   损伤只用颜色表达 (剩余越薄越红橙), 不做几何描边;
//   毁块处断开成缺口; 转角用相邻板法线均值 → 平滑折线。
// ============================================================

struct RingSample {
    sf::Vector2f pos;
    sf::Vector2f n;
    float frontOff = 0.f;
    float backOff  = 0.f;
    bool  destroyed = false;
};

static sf::Vector2f norm2(const sf::Vector2f& v) {
    float l = std::sqrt(v.x * v.x + v.y * v.y);
    return (l > 1e-9f) ? sf::Vector2f(v.x / l, v.y / l) : sf::Vector2f(0.f, 1.f);
}

// 单点采样: 读该位置甲块的毁坏状态 →
//   带宽由原始厚度决定 (名义宽度, 屏幕恒定饱和), 不随损伤变化;
//   损伤只通过颜色表达 (shadeDamage 红渐变), 不做几何描边。
static void samplePlate(const ArmorPlate& p, float t, const sf::Vector2f& n,
                        float pxPerMeter, RingSample& out) {
    out.n = n;
    out.pos = p.localA + (p.localB - p.localA) * t;

    if (!p.blocks.empty() && p.blockWidth_m > 0.f) {
        float s = t * p.length;
        int idx = std::clamp(static_cast<int>(std::floor(s / p.blockWidth_m)),
                             0, static_cast<int>(p.blocks.size()) - 1);
        out.destroyed = p.blocks[idx].destroyed;
    }
    if (out.destroyed) { out.frontOff = 0.f; out.backOff = 0.f; return; }

    // 名义带宽 (px) → 世界米 (半宽), 对称
    float totalPx = std::clamp(p.originalThickness_m * BAND_GAIN_PXM,
                               BAND_MIN_PX, BAND_MAX_PX);
    float halfW = (totalPx * 0.5f) / pxPerMeter;
    out.frontOff = halfW;
    out.backOff  = halfW;
}

// ============================================================
// 组内甲片 → 链分解 (环或条带)
//   环:   全部顶点 2 度 → 任意起点走到闭合
//   条带: 恰有两个 1 度端点 → 从一端出发走到另一端 (覆盖整条)
// 断开的分量 → 多条链, 每条都返回 (兜底, 不丢孤儿板)
// ============================================================
struct Chain {
    std::vector<int> order;
    bool closed = false;
};

static void buildChains(const std::vector<ArmorPlate>& plates,
                        const std::vector<int>& groupPlates,
                        std::vector<Chain>& chains) {
    const int n = static_cast<int>(groupPlates.size());
    if (n == 0) return;
    std::vector<bool> used(n, false);

    auto near = [](const sf::Vector2f& a, const sf::Vector2f& b) {
        return std::abs(a.x - b.x) < 1e-4f && std::abs(a.y - b.y) < 1e-4f;
    };

    // 顶点度数 (接触的板数); 1 度 = 条带端点
    std::vector<sf::Vector2f> verts;
    std::vector<int> deg;
    auto vertIdx = [&](const sf::Vector2f& v) -> int {
        for (int i = 0; i < static_cast<int>(verts.size()); ++i)
            if (near(verts[i], v)) return i;
        verts.push_back(v);
        deg.push_back(0);
        return static_cast<int>(verts.size()) - 1;
    };
    for (int i = 0; i < n; ++i) {
        const auto& p = plates[groupPlates[i]];
        ++deg[vertIdx(p.localA)];
        ++deg[vertIdx(p.localB)];
    }

    // 从 startIdx 板出发走链; fromA=true → 从 localA 侧出发
    auto walkFrom = [&](int startIdx, bool fromA, Chain& out) {
        const auto& sp = plates[groupPlates[startIdx]];
        out.order.clear();
        out.order.push_back(groupPlates[startIdx]);
        used[startIdx] = true;
        sf::Vector2f cur = fromA ? sp.localB : sp.localA;
        sf::Vector2f v0  = fromA ? sp.localA : sp.localB;
        while (static_cast<int>(out.order.size()) < n) {
            bool found = false;
            for (int i = 0; i < n; ++i) {
                if (used[i]) continue;
                const auto& p = plates[groupPlates[i]];
                if (near(p.localA, cur)) { out.order.push_back(groupPlates[i]); used[i] = true; cur = p.localB; found = true; break; }
                if (near(p.localB, cur)) { out.order.push_back(groupPlates[i]); used[i] = true; cur = p.localA; found = true; break; }
            }
            if (!found) break;
        }
        out.closed = near(cur, v0);
    };

    while (true) {
        // 起点: 优先含 1 度端点的板 (条带从端点出发), 否则第一个未用板 (环)
        int startIdx = -1;
        bool fromA = true;
        for (int i = 0; i < n; ++i) {
            if (used[i]) continue;
            const auto& p = plates[groupPlates[i]];
            if (deg[vertIdx(p.localA)] == 1) { startIdx = i; fromA = true;  break; }
            if (deg[vertIdx(p.localB)] == 1) { startIdx = i; fromA = false; break; }
            if (startIdx < 0) startIdx = i;   // 兜底: 环的任意起点
        }
        if (startIdx < 0) break;
        Chain c;
        walkFrom(startIdx, fromA, c);
        if (!c.order.empty()) chains.push_back(std::move(c));
    }
}

// 板内块区间聚合: 段毁比例 (缺口判定) + 平均剩余比例 (红色驱动)
struct SegAgg {
    float destroyedRatio = 0.f;   // 已毁块比例
    float remainingFrac  = 1.f;   // 平均剩余厚度 / 原始厚度
};
static SegAgg aggregateSegment(const ArmorPlate& p, float s0, float s1) {
    SegAgg a;
    if (p.blocks.empty() || p.blockWidth_m <= 0.f) return a;
    int k0 = static_cast<int>(std::floor(s0 / p.blockWidth_m));
    int k1 = static_cast<int>(std::floor((s1 - 1e-6f) / p.blockWidth_m));
    k1 = std::min(k1, static_cast<int>(p.blocks.size()) - 1);
    if (k1 < k0) return a;
    int dead = 0, cnt = k1 - k0 + 1;
    float sum = 0.f;
    for (int k = k0; k <= k1; ++k) {
        if (p.blocks[k].destroyed) ++dead;
        sum += std::max(0.f, p.blocks[k].remaining_m(p.originalThickness_m));
    }
    a.destroyedRatio = static_cast<float>(dead) / cnt;
    if (p.originalThickness_m > 1e-6f)
        a.remainingFrac = sum / (cnt * p.originalThickness_m);
    return a;
}

void buildRibbons(sf::VertexArray& va, const ArmorSystem& armor, float pxPerMeter) {
    const auto& plates = armor.GetPlates();

    // ── 分组: (layerId, moduleId) → plate 索引 ──
    struct GroupKey { int layer; int module; };
    std::vector<std::pair<GroupKey, std::vector<int>>> groups;
    for (int i = 0; i < static_cast<int>(plates.size()); ++i) {
        GroupKey key{plates[i].layerId, plates[i].moduleId};
        auto it = std::find_if(groups.begin(), groups.end(),
            [&](const auto& g) { return g.first.layer == key.layer && g.first.module == key.module; });
        if (it == groups.end()) groups.emplace_back(key, std::vector<int>{i});
        else it->second.push_back(i);
    }

    for (const auto& g : groups) {
        const GroupKey key = g.first;
        const auto& groupPlates = g.second;

        // 分解为链 (环或条带); 断开的分量多条, 每条都渲染
        std::vector<Chain> chains;
        buildChains(plates, groupPlates, chains);
        if (chains.empty()) continue;

        const bool moduleDead = (key.module >= 0) && armor.IsModuleDestroyed(key.module);

        for (const auto& chain : chains) {
            const auto& order = chain.order;
            const bool closed = chain.closed;
            if (order.empty()) continue;

            // ── 每板法线 (供转角均值) ──
            std::vector<sf::Vector2f> plateNormals(order.size());
            for (size_t k = 0; k < order.size(); ++k) {
                const auto& p = plates[order[k]];
                sf::Vector2f d = p.localB - p.localA;
                plateNormals[k] = norm2(sf::Vector2f(d.y, -d.x));
            }

            // ── 链上采样 (每板 N_SEG+1 点; 内部转角用相邻板法线均值 → 平滑,
            //    链的两端点用本板法线 → 自然起止) ──
            std::vector<RingSample> ringSamples;
            ringSamples.reserve(order.size() * (N_SEG + 1));
            for (size_t k = 0; k < order.size(); ++k) {
                const auto& p = plates[order[k]];
                const sf::Vector2f& nk    = plateNormals[k];
                const sf::Vector2f& nPrev = plateNormals[(k + order.size() - 1) % order.size()];
                const sf::Vector2f& nNext = plateNormals[(k + 1) % order.size()];
                const bool firstInChain = (k == 0);
                const bool lastInChain  = (k + 1 == order.size());
                for (int i = 0; i <= N_SEG; ++i) {
                    float t = static_cast<float>(i) / N_SEG;
                    sf::Vector2f n = nk;
                    if (i == 0 && (closed || !firstInChain))
                        n = norm2(nPrev + nk);
                    else if (i == N_SEG && (closed || !lastInChain))
                        n = norm2(nk + nNext);
                    RingSample s;
                    samplePlate(p, t, n, pxPerMeter, s);
                    ringSamples.push_back(s);
                }
            }

            // ── 板内段 quad 发射 (端点块毁 → 缺口; 段毁比例 ≥1 → 缺口) ──
            size_t base = 0;
            for (size_t k = 0; k < order.size(); ++k) {
                const auto& p = plates[order[k]];
                sf::Color colBase = (key.module >= 0) ? moduleColor(armor, key.module)
                                                      : hullLayerTint(armor, p);
                const bool plateDead = p.IsDestroyed();
                for (int i = 0; i < N_SEG; ++i) {
                    const auto& a = ringSamples[base + i];
                    const auto& b = ringSamples[base + i + 1];
                    if (a.destroyed || b.destroyed) continue;   // 该处甲块已打穿 → 缺口
                    SegAgg agg = aggregateSegment(p, p.length * i / N_SEG,
                                                     p.length * (i + 1) / N_SEG);
                    if (agg.destroyedRatio >= 1.f) continue;    // 整段毁 → 缺口
                    bool burn = plateDead || moduleDead;
                    sf::Color col = shadeDamage(colBase, agg.remainingFrac, burn);
                    emitQuad(va,
                             a.pos + a.n * a.frontOff, a.pos - a.n * a.backOff,
                             b.pos - b.n * b.backOff, b.pos + b.n * b.frontOff,
                             col);
                }
                base += N_SEG + 1;
            }
        }
    }
}

// ============================================================
// 模块填充
// 从模块 plates 重建多边形(Rect/Trap 各 4 板 → 连续去重得 4 角),
// 颜色随 health 变暗,DESTROYED 近黑残骸。
// ============================================================
bool rebuildModulePolygon(const ArmorSystem& armor, int moduleId,
                          std::vector<sf::Vector2f>& out) {
    out.clear();
    const auto& plates = armor.GetPlates();

    // 连续去重:BuildModules 的 verts 按顺序连边,localA 首尾相接
    for (const auto& p : plates) {
        if (p.moduleId != moduleId) continue;
        if (out.empty() || p.localA != out.back()) out.push_back(p.localA);
    }

    // 兜底:全局去重 + 质心角向排序成凸多边形
    if (out.size() < 3) {
        std::vector<sf::Vector2f> pts;
        for (const auto& p : plates) {
            if (p.moduleId == moduleId) { pts.push_back(p.localA); pts.push_back(p.localB); }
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

void buildModuleFills(sf::VertexArray& va, const ArmorSystem& armor) {
    std::vector<sf::Vector2f> poly;
    for (int m = 0; m < armor.GetModuleCount(); ++m) {
        if (!rebuildModulePolygon(armor, m, poly)) continue;
        const auto* def = armor.GetModuleDef(m);
        sf::Color col = def ? def->color : sf::Color(150, 150, 160);
        float k = 1.f;
        if (def) {
            switch (def->health) {
                case ModuleHealth::DAMAGED:   k = 0.55f; break;
                case ModuleHealth::DESTROYED:
                    k = 0.15f;
                    col = sf::Color(col.r * 0.15f + 30, col.g * 0.15f, col.b * 0.15f);
                    break;
                default: break;
            }
        }
        sf::Color cc(toU8(col.r * k), toU8(col.g * k), toU8(col.b * k),
                     toU8(MODULE_FILL_ALPHA * 255.f));

        // 质心扇形三角填充(凸多边形:Rect/Trap 均凸)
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

// ============================================================
// 体积填充 — "这是舰船的体积"
// 取包络层(几何范围最大的 hull 层,几何规则非身份规则),
// 按 y 采样左右轮廓堆横向 quad;alpha 随包络层块毁比例变暗。
// ============================================================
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
    int layer = selectEnvelopeLayer(armor);
    if (layer < 0) return;

    std::vector<const ArmorPlate*> lps;
    for (const auto& p : armor.GetPlates())
        if (p.moduleId == -1 && p.layerId == layer) lps.push_back(&p);
    if (lps.empty()) return;

    float y0 = 1e30f, y1 = -1e30f;
    for (const auto* p : lps) {
        y0 = std::min(y0, std::min(p->localA.y, p->localB.y));
        y1 = std::max(y1, std::max(p->localA.y, p->localB.y));
    }
    if (y1 - y0 < 1e-6f) return;

    // 包络层块毁比例 → 体积 alpha 损伤键控
    int tot = 0, dead = 0;
    for (const auto* p : lps)
        for (const auto& b : p->blocks) { ++tot; if (b.destroyed) ++dead; }
    float outerRatio = tot > 0 ? static_cast<float>(dead) / tot : 0.f;
    sf::Color fillCol(FILL_RGB.r, FILL_RGB.g, FILL_RGB.b,
                      toU8(FILL_ALPHA * (1.f - 0.6f * outerRatio) * 255.f));

    // y 采样 → 左右轮廓 → 横向 quad 堆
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

}  // namespace

// ============================================================
// 公开入口
// ============================================================
namespace ShipRenderer {

void draw(sf::RenderTarget& target, const ArmorSystem& armor) {
    // 世界→像素比例(不依赖 getTransform,避免 viewport 语义坑)
    const auto& view = target.getView();
    float pxPerMeter = (static_cast<float>(target.getSize().x) * view.getViewport().size.x)
                       / view.getSize().x;
    if (!(pxPerMeter > 0.f) || pxPerMeter > 1e6f) pxPerMeter = 1.f;

    sf::VertexArray fills(sf::PrimitiveType::Triangles);   // 体积 + 模块
    sf::VertexArray bands(sf::PrimitiveType::Triangles);   // 甲带

    buildVolumeFill(fills, armor);
    buildModuleFills(fills, armor);
    buildRibbons(bands, armor, pxPerMeter);

    // 本地 → 世界(统一过 armor 变换)
    for (sf::Vertex& v : fills) v.position = armor.LocalToWorld(v.position);
    for (sf::Vertex& v : bands) v.position = armor.LocalToWorld(v.position);

    // 层序:体积/模块(半透明垫底) → 甲带。顺序错会看到填充盖住甲带。
    target.draw(fills);
    target.draw(bands);
}

bool isWireframe() { return g_wireframe; }
void toggleWireframe() { g_wireframe = !g_wireframe; }

}  // namespace ShipRenderer
