#pragma once
#include "../contract/ArmorPlate.h"
#include "../core/Constants.h"
#include <SFML/System/Vector2.hpp>
#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

// ============================================================
// ModuleGeometry — 模块多边形（装配与编辑器共用的唯一实现）
// ============================================================
// 锚点坐标系：底部中心 = (0,0)，模块本体向局部 −y 延伸 2hh。
// 顶点顺序与旧 BuildModules 一致（顶左→顶右→底右→底左），保证各边 A→B 法向朝外
// （ArmorSystem::ApplyImpact 的坑/崩落面语义）。
// ============================================================

inline std::vector<sf::Vector2f> ModuleLocalPolygon(const ModuleSpec& g) {
    std::vector<sf::Vector2f> v;
    const float hw = g.hw, hh = g.hh;

    // ★ 本体朝 +y（垂发）：锚点边 = 发射面（y=0），本体向船内延伸 2hh。
    //   边序与朝 −y 时同义：边 2 = 锚点边（发射面），边 0 = 远端。
    if (g.bodyPositiveY) {
        return {{-hw, 2.f * hh}, {hw, 2.f * hh}, {hw, 0.f}, {-hw, 0.f}};
    }

    if (g.shape == ModuleShape::Rect) {
        v = {{-hw, -2.f * hh}, {hw, -2.f * hh}, {hw, 0.f}, {-hw, 0.f}};
    } else if (g.shape == ModuleShape::Trap) {
        const float bhw = (g.bottomHW > 0.f) ? g.bottomHW : hw;
        v = {{-hw, -2.f * hh}, {hw, -2.f * hh}, {bhw, 0.f}, {-bhw, 0.f}};
    } else {
        const float H = std::max(hw, hh);
        const float r = std::min(hw, hh);
        const float E = 0.41421356f;   // tan(22.5°) = √2−1
        if (std::abs(hw - hh) < 1e-4f) {
            v.reserve(8);
            for (int k = 0; k < 8; ++k) {
                const float th = (22.5f + 45.f * k) * Const::PI / 180.f;
                v.emplace_back(hw * std::cos(th), hh * std::sin(th));
            }
        } else {
            const std::vector<sf::Vector2f> body = {
                {-r,     -H + r},
                {-r,     -H + r * (1.f - E)},
                {-r * E, -H},
                { r * E, -H},
                { r,     -H + r * (1.f - E)},
                { r,     -H + r},
                { r,      H - r},
                { r,      H - r * (1.f - E)},
                { r * E,  H},
                {-r * E,  H},
                {-r,      H - r * (1.f - E)},
                {-r,      H - r},
            };
            v.reserve(body.size());
            for (const auto& p : body)
                v.emplace_back(hw > hh ? sf::Vector2f(p.y, p.x) : p);
        }
        for (auto& p : v) p.y -= hh;   // 底部 +hh → 0，顶部 −hh → −2hh
    }
    return v;
}

// 附带结构（矩形弹药库/旋转结构）的局部顶点：锚点坐标系，+y = 模块下沿之外。
// 上边 = offset，向下延伸 length；横向以模块中线对称（无横向偏移）。
inline std::vector<sf::Vector2f> ModuleAttachmentLocalPolygon(const ModuleSpec& g) {
    const ModuleAttachment& a = g.attachment;
    if (!a.enabled || a.width_m <= 0.f || a.length_m <= 0.f) return {};
    const float hw = a.width_m * 0.5f;
    return {{-hw, a.offset_m}, {hw, a.offset_m},
            {hw, a.offset_m + a.length_m}, {-hw, a.offset_m + a.length_m}};
}

// 锚点坐标 → 舰船本地坐标（绕锚点旋转）
inline sf::Vector2f ModuleLocalToShip(const ModuleSpec& g, const sf::Vector2f& p) {
    const float rad = g.rotation_deg * Const::PI / 180.f;
    const float c = std::cos(rad), s = std::sin(rad);
    return {g.cx + p.x * c - p.y * s, g.cy + p.x * s + p.y * c};
}

// ── 模块占地 → 船体甲片裁剪（装配与编辑器共用）──
inline std::vector<std::vector<sf::Vector2f>> ModuleFootprints(const ModuleSpec& g) {
    std::vector<std::vector<sf::Vector2f>> out;
    auto add = [&](const std::vector<sf::Vector2f>& local) {
        if (local.size() < 3) return;
        std::vector<sf::Vector2f> v;
        v.reserve(local.size());
        for (const auto& p : local) v.push_back(ModuleLocalToShip(g, p));
        out.push_back(std::move(v));
    };
    add(ModuleLocalPolygon(g));
    add(ModuleAttachmentLocalPolygon(g));
    return out;
}

// 点是否在凸多边形内（以质心所在侧为内部，不依赖顶点绕向）。
inline bool PointInConvex(const sf::Vector2f& p, const std::vector<sf::Vector2f>& poly) {
    const size_t n = poly.size();
    if (n < 3) return false;
    sf::Vector2f c(0.f, 0.f);
    for (const auto& v : poly) c += v;
    c /= static_cast<float>(n);
    for (size_t i = 0; i < n; ++i) {
        const sf::Vector2f& a = poly[i];
        const sf::Vector2f& b = poly[(i + 1) % n];
        const sf::Vector2f e = b - a;
        const float side = e.x * (c.y - a.y) - e.y * (c.x - a.x);
        const float v = e.x * (p.y - a.y) - e.y * (p.x - a.x);
        if (side >= 0.f ? (v < -1e-5f) : (v > 1e-5f)) return false;
    }
    return true;
}

inline bool PointInFootprints(const sf::Vector2f& p,
                              const std::vector<std::vector<sf::Vector2f>>& polys) {
    for (const auto& poly : polys)
        if (PointInConvex(p, poly)) return true;
    return false;
}

// 线段 a→b 落在凸多边形内部的参数区间 [t0,t1]；false = 无有效交集。
inline bool SegmentConvexInsideInterval(const sf::Vector2f& a, const sf::Vector2f& b,
                                        const std::vector<sf::Vector2f>& poly,
                                        float& t0, float& t1) {
    const size_t n = poly.size();
    if (n < 3) return false;
    sf::Vector2f c(0.f, 0.f);
    for (const auto& v : poly) c += v;
    c /= static_cast<float>(n);
    const sf::Vector2f d = b - a;
    float lo = 0.f, hi = 1.f;
    for (size_t i = 0; i < n; ++i) {
        const sf::Vector2f& pa = poly[i];
        const sf::Vector2f& pb = poly[(i + 1) % n];
        const sf::Vector2f e = pb - pa;
        const float side = e.x * (c.y - pa.y) - e.y * (c.x - pa.x);
        if (std::abs(side) < 1e-8f) continue;
        const float cc = side * (e.x * (a.y - pa.y) - e.y * (a.x - pa.x));
        const float kk = side * (e.x * d.y - e.y * d.x);
        if (std::abs(kk) < 1e-8f) {
            if (cc < -1e-5f) return false;
            continue;
        }
        const float t = -cc / kk;
        if (kk > 0.f) lo = std::max(lo, t);
        else          hi = std::min(hi, t);
        if (lo > hi) return false;
    }
    t0 = lo;
    t1 = hi;
    return hi > lo + 1e-6f;
}

// 自动剔除范围：在模块占地的两个交点上、沿甲片方向各多剔除 0.1m。
inline constexpr float kModuleClipMargin_m = 0.1f;

// 线段减去所有凸多边形后的可见参数区间（[0,1] 内、按顺序）。
// margin_m > 0 时每个被剔除区间向两端各扩 margin_m（沿线段方向）。
inline std::vector<std::pair<float, float>> VisibleSegmentIntervals(
    const sf::Vector2f& a, const sf::Vector2f& b,
    const std::vector<std::vector<sf::Vector2f>>& clipPolys,
    float margin_m = 0.f) {
    const float len = std::hypot(b.x - a.x, b.y - a.y);
    const float mt = (len > 1e-6f) ? (margin_m / len) : 0.f;
    std::vector<std::pair<float, float>> cuts;
    for (const auto& poly : clipPolys) {
        float t0, t1;
        if (SegmentConvexInsideInterval(a, b, poly, t0, t1)) {
            const float s = std::max(0.f, t0 - mt);
            const float e = std::min(1.f, t1 + mt);
            if (e > s + 1e-6f) cuts.emplace_back(s, e);
        }
    }
    std::sort(cuts.begin(), cuts.end());
    std::vector<std::pair<float, float>> vis;
    float cur = 0.f;
    for (const auto& [s, e] : cuts) {
        if (s > cur + 1e-6f) vis.emplace_back(cur, s);
        cur = std::max(cur, e);
        if (cur >= 1.f) break;
    }
    if (cur < 1.f - 1e-6f) vis.emplace_back(cur, 1.f);
    return vis;
}

// 存储甲片能否镜像：中线竖片镜像无意义；跨中线片会自重叠。
inline bool HullPlateMirrorable(const HullPlateDef& p) {
    if (p.a.x == 0.f && p.b.x == 0.f) return false;
    return p.a.x * p.b.x >= 0.f;
}
