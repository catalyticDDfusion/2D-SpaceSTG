#pragma once
#include <SFML/System/Vector2.hpp>
#include <vector>
#include <algorithm>
#include <cmath>
#include "../../contract/ArmorPlate.h"
#include "core/Constants.h"   // Const::PI / Const::TWO_PI

// ============================================================
// AngleSweep — 射线角扫描线（尾焰 / 核弹 共用）
// ============================================================
// 目的：把「每射线 × 全部甲片」换成「每射线 × 该角度活跃甲片」。
// 原理：一片甲片相对原点张开的角区间 = "能命中它的射线方向集合"（凸集性质）；
//       沿角排序后扫描，即得任意角度的候选集（典型 6~20 片，而非 P 片）。
// ★ 只决定候选集；真正的命中判定仍由 LineSegmentIntersect 给出
//   （平行 / u∈[0,1] / t>1e-6 全部保留），故此剪枝不改变结果。
// 用法：build() 一次 → 每条射线 advance() 后取 active 传给 ApplyRay 的 cand。
//   角度均以【基准角 lbase】为参考（刚体变换保角，世界/局部相对角一致）。
// ============================================================
namespace angleSweep {

// 角区间外扩容差：抵消 atan2 / 局部变换往返的浮点误差，并兜住"射线正好掠过甲片端点"
inline constexpr float kAngEps = 1e-4f;

struct Event {
    float angle;   // 相对基准角 lbase
    int   idx;     // 甲片索引
    bool  add;     // true = 进入活跃集, false = 离开
};

struct Sweep {
    std::vector<Event> events;   // 每目标重建
    std::vector<int>   active;   // 当前角度上的活跃甲片（含恒参与/兜底项）
    size_t             cursor = 0;
};

// 构建：甲片相对 lp 的角区间 ∩ [wLo, wHi]（两个角度均相对 lbase）。
//   - 已毁甲片跳过；
//   - 角区间跨背面（hi-lo > π，原点极近甲片或在线上）→ 该甲片恒参与（兜底，宁多测不漏）；
//   - 与窗口无交集 → 不参与。
inline void build(Sweep& sw, const std::vector<ArmorPlate>& plates,
                  sf::Vector2f lp, float lbase, float wLo, float wHi) {
    sw.events.clear();
    sw.active.clear();
    sw.cursor = 0;
    for (int i = 0; i < static_cast<int>(plates.size()); ++i) {
        if (plates[i].IsDestroyed()) continue;
        const sf::Vector2f dA = plates[i].localA - lp;
        const sf::Vector2f dB = plates[i].localB - lp;
        float tA = std::remainder(std::atan2(dA.y, dA.x) - lbase, Const::TWO_PI);
        float tB = std::remainder(std::atan2(dB.y, dB.x) - lbase, Const::TWO_PI);
        float lo = std::min(tA, tB), hi = std::max(tA, tB);
        if (hi - lo > Const::PI) {
            sw.active.push_back(i);   // 角区间不可靠 → 恒参与（兜底，宁多测不漏）
            continue;
        }
        if (hi < wLo || lo > wHi) continue;   // 完全在窗口外 → 永不命中
        sw.events.push_back({std::max(lo, wLo) - kAngEps, i, true});
        sw.events.push_back({std::min(hi, wHi) + kAngEps, i, false});
    }
    std::sort(sw.events.begin(), sw.events.end(),
        [](const Event& x, const Event& y) { return x.angle < y.angle; });
}

// 推进扫描线到角度 rel（相对 lbase）：把角 ≤ rel 的事件全部处理完，维护 active。
inline void advance(Sweep& sw, float rel) {
    while (sw.cursor < sw.events.size() && sw.events[sw.cursor].angle <= rel) {
        const Event& e = sw.events[sw.cursor++];
        if (e.add) {
            sw.active.push_back(e.idx);
        } else {
            for (size_t k = 0; k < sw.active.size(); ++k) {
                if (sw.active[k] == e.idx) {
                    sw.active[k] = sw.active.back();
                    sw.active.pop_back();
                    break;
                }
            }
        }
    }
}

} // namespace angleSweep
