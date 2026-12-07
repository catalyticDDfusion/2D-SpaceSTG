#pragma once
#include "ShipConfig.h"
#include <algorithm>
#include <cmath>
#include <vector>

// ============================================================
// VlsLayout — 垂发几何推导 + 坑位装填（编辑器 / 装配 / 运行期唯一实现）
// ============================================================
// 轴：长 = 横向槽（屏幕内）；深 = 坑深（屏幕内，出筒方向）；宽 = 纵向槽（第三维，投影）。
//   长 = 槽宽·横向槽数 + 2·侧甲厚
//   宽 = 槽宽·纵向槽数 + 2·侧甲厚
//   深 = 正面甲厚 + 槽深
// 坑位排列：先纵向后横向（idx = 横向 × cellsDeep + 纵向）。
// ============================================================

namespace VlsLayout {

// 单坑容量 = 并列数 × 层数。
//   并列：弹宽 < 槽宽/3 → 4；< 槽宽/2 → 2；否则 1。
//   层数：电磁 → floor(槽深/弹长)；冷气/火药 → 1（不论多深只一层）。
inline int CellCapacity(VlsLaunchMode mode, float cellWidth_m, float cellDepth_m,
                        const MissileAmmoType& a) {
    int abreast = 1;
    if (a.bodyWidth < cellWidth_m * (1.f / 3.f))      abreast = 4;
    else if (a.bodyWidth < cellWidth_m * 0.5f)        abreast = 2;

    int layers = 1;
    if (mode == VlsLaunchMode::Electromagnetic && a.bodyLength > 0.f && cellDepth_m > 0.f) {
        layers = static_cast<int>(std::floor(cellDepth_m / a.bodyLength));
        if (layers < 1) layers = 1;
    }
    return abreast * layers;
}

inline int CellCapacity(const VlsDef& d, const MissileAmmoType& a) {
    return CellCapacity(d.mode, d.cellWidth_m, d.cellDepth_m, a);
}

// 弹种能否进坑：弹宽 < 槽宽，弹长 < 槽深（校验用槽位宽度与槽深）。
inline bool AmmoFits(const VlsDef& d, const MissileAmmoType& a) {
    return a.bodyWidth > 0.f && a.bodyLength > 0.f
        && a.bodyWidth < d.cellWidth_m && a.bodyLength < d.cellDepth_m;
}

inline int CellCount(const VlsDef& d) {
    return std::max(1, d.cellsAcross) * std::max(1, d.cellsDeep);
}

// 单坑 layout（Repack 产出；运行期 VlsLauncher 直接照此建格）。
// ★ 只存装填表下标：弹种对象留在 VlsDef::load 里，坑位不拷贝弹种（避免逐格拷贝）。
struct CellSpec {
    int loadIdx = -1;   // 引用的装填条目下标（-1 = 空坑）
    int count   = 0;
};

// 装填重排：
//   从 00 格起按「先纵向后横向」逐格填，一格只放一种弹；
//   填满一格才进下一格；某弹种没填满当前格时，剩余空间作废、下一种弹另起一格；
//   超出容量的部分丢弃，并把实际装填数回写到 load[].count（显示/存档都用实际值）。
inline void Repack(VlsDef& d, std::vector<CellSpec>* outCells = nullptr) {
    d.cellsAcross = std::max(1, d.cellsAcross);
    d.cellsDeep   = std::max(1, d.cellsDeep);

    const int n = CellCount(d);
    std::vector<int> used(static_cast<size_t>(n), 0);   // 每格已装数
    std::vector<CellSpec> cells;
    if (outCells) cells.assign(static_cast<size_t>(n), CellSpec{});

    int idx = 0;   // 坑位序号：先纵向后横向
    for (int li = 0; li < static_cast<int>(d.load.size()); ++li) {
        VlsLoadSlot& s = d.load[static_cast<size_t>(li)];
        s.count = std::max(0, s.count);
        if (idx >= n || s.count == 0 || !AmmoFits(d, s.ammo)) {
            s.count = 0;          // 无空格 / 装不下 → 全部丢弃
            continue;
        }

        const int cap = CellCapacity(d, s.ammo);
        int remain = s.count;
        int guard = 0;
        while (remain > 0 && idx < n) {
            if (++guard > 4 * n + 1024) break;    // 保险：容量异常时不至于原地打转
            const int room = cap - used[static_cast<size_t>(idx)];
            if (room <= 0) { ++idx; continue; }   // 该格已满（跨弹种）→ 下一个格
            const int take = std::min(remain, room);
            used[static_cast<size_t>(idx)] += take;
            remain -= take;
            // ★ 写进函数内的 cells（已按 n 定容），最后整体 move 给调用方；
            //   不能在循环里写 *outCells —— 调用方传入的是空 vector。
            if (outCells && used[static_cast<size_t>(idx)] == take)
                cells[static_cast<size_t>(idx)].loadIdx = li;
            if (outCells) cells[static_cast<size_t>(idx)].count += take;
            if (used[static_cast<size_t>(idx)] >= cap) ++idx;   // 填满 → 下一格
        }
        s.count -= remain;       // 丢弃装不下的部分

        // 本弹种已结束但当前格没填满 → 该格剩余空间作废，下一种弹另起一格
        if (idx < n && used[static_cast<size_t>(idx)] > 0
            && used[static_cast<size_t>(idx)] < cap)
            ++idx;
    }

    if (outCells) *outCells = std::move(cells);
}

// 出筒初速（弹射方式决定，用户给定）：电磁 20 m/s，冷气/火药 50 m/s。
inline float EjectSpeed_mps(VlsLaunchMode mode) {
    return (mode == VlsLaunchMode::Electromagnetic) ? 20.f : 50.f;
}

// 屏幕内长/宽（含两侧甲厚）；深（正面甲厚 + 槽深）。
inline float Length_m(const VlsDef& d, float sideArmor_m) {
    return d.cellWidth_m * static_cast<float>(std::max(1, d.cellsAcross)) + 2.f * sideArmor_m;
}
inline float Width_m(const VlsDef& d, float sideArmor_m) {
    return d.cellWidth_m * static_cast<float>(std::max(1, d.cellsDeep)) + 2.f * sideArmor_m;
}
inline float Depth_m(const VlsDef& d, float frontArmor_m) {
    return frontArmor_m + d.cellDepth_m;
}

// 派生几何回填：长/宽是反推量（槽数 + 槽宽 + 甲厚），hw/hh 不落盘。
//   同时把本体朝向/吸附方式置为垂发的变体（ModuleGeometry / 编辑器共用）。
inline void SyncModule(ShipModule& m) {
    if (m.role != ModuleRole::VerticalLauncher) return;

    VlsDef& d = m.vls;
    d.cellsAcross = std::max(1, d.cellsAcross);
    d.cellsDeep   = std::max(1, d.cellsDeep);
    d.cellWidth_m = std::max(0.01f, d.cellWidth_m);
    d.cellDepth_m = std::max(0.01f, d.cellDepth_m);
    d.cooldown_s  = std::max(0.001f, d.cooldown_s);

    Repack(d);   // 装填表 → 实际装填数（超量丢弃会回写到这里）

    m.geom.shape         = ModuleShape::Rect;
    m.geom.attachment.enabled = false;
    m.geom.bodyPositiveY = true;
    m.geom.snap          = ModuleSnap::FaceEmbedded;

    const float side  = std::max(0.f, m.geom.thickness);
    const float front = (m.geom.thicknessFront >= 0.f) ? m.geom.thicknessFront : side;
    m.geom.hw       = 0.5f * Length_m(d, side);
    m.geom.hh       = 0.5f * Depth_m(d, front);
    m.geom.bottomHW = 0.f;
}

}  // namespace VlsLayout
