#include "ArmorSpatialIndex.h"
#include "../../contract/ArmorPlate.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace {

// 网格单元边长 (m)：与 ShipHardware::kSegLen_m = 1m 的分段尺度同量级。
constexpr float kGridCellSize_m = 2.f;
// 极端尺寸装甲的兜底：不建巨大网格，直接走全甲片回退。
constexpr int kMaxGridAxis = 4096;
constexpr long long kMaxGridCells = 1LL << 20;

long long cellCoord(double v, double origin, double cellSize) {
    return static_cast<long long>(std::floor((v - origin) / cellSize));
}

int clampInt(long long v, int lo, int hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return static_cast<int>(v);
}

}  // namespace

void ArmorSpatialIndex::clear() {
    m_min = {};
    m_max = {};
    m_cols = 0;
    m_rows = 0;
    m_cellSize = 0.f;
    m_plateCount = 0;
    m_valid = false;
    m_cells.clear();
    m_seen.clear();
    m_stamp = 0;
}

void ArmorSpatialIndex::build(const std::vector<ArmorPlate>& plates) {
    clear();
    m_plateCount = plates.size();
    if (plates.empty()) return;

    float minX = std::numeric_limits<float>::infinity();
    float minY = minX, maxX = -minX, maxY = -minX;
    for (const ArmorPlate& p : plates) {
        minX = std::min(minX, std::min(p.localA.x, p.localB.x));
        minY = std::min(minY, std::min(p.localA.y, p.localB.y));
        maxX = std::max(maxX, std::max(p.localA.x, p.localB.x));
        maxY = std::max(maxY, std::max(p.localA.y, p.localB.y));
    }
    if (!(std::isfinite(minX) && std::isfinite(minY)
          && std::isfinite(maxX) && std::isfinite(maxY)))
        return;

    m_cellSize = kGridCellSize_m;
    m_min = {minX, minY};
    m_max = {maxX, maxY};
    const double spanX = static_cast<double>(maxX) - minX;
    const double spanY = static_cast<double>(maxY) - minY;
    const long long cols = static_cast<long long>(std::floor(spanX / m_cellSize)) + 1;
    const long long rows = static_cast<long long>(std::floor(spanY / m_cellSize)) + 1;
    if (cols <= 0 || rows <= 0 || cols > kMaxGridAxis || rows > kMaxGridAxis
        || cols * rows > kMaxGridCells)
        return;   // m_valid=false → 查询返回全部甲片

    m_cols = static_cast<int>(cols);
    m_rows = static_cast<int>(rows);
    m_cells.resize(static_cast<std::size_t>(m_cols) * static_cast<std::size_t>(m_rows));
    m_seen.assign(plates.size(), 0);

    for (int i = 0; i < static_cast<int>(plates.size()); ++i) {
        const ArmorPlate& p = plates[i];
        const float ax = std::min(p.localA.x, p.localB.x);
        const float bx = std::max(p.localA.x, p.localB.x);
        const float ay = std::min(p.localA.y, p.localB.y);
        const float by = std::max(p.localA.y, p.localB.y);
        const int x0 = clampInt(cellCoord(ax, minX, m_cellSize), 0, m_cols - 1);
        const int x1 = clampInt(cellCoord(bx, minX, m_cellSize), 0, m_cols - 1);
        const int y0 = clampInt(cellCoord(ay, minY, m_cellSize), 0, m_rows - 1);
        const int y1 = clampInt(cellCoord(by, minY, m_cellSize), 0, m_rows - 1);
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x)
                m_cells[static_cast<std::size_t>(y) * m_cols + x].push_back(i);
    }
    m_valid = true;
}

void ArmorSpatialIndex::collectCandidates(sf::Vector2f localStart,
                                         sf::Vector2f localEnd,
                                         std::vector<int>& out) {
    out.clear();
    if (m_plateCount == 0 || !m_valid) {
        out.resize(m_plateCount);
        for (std::size_t i = 0; i < m_plateCount; ++i) out[i] = static_cast<int>(i);
        return;
    }

    const double ax = localStart.x, ay = localStart.y;
    const double bx = localEnd.x, by = localEnd.y;
    const double segMinX = std::min(ax, bx), segMaxX = std::max(ax, bx);
    const double segMinY = std::min(ay, by), segMaxY = std::max(ay, by);
    // 保守早退：线段 AABB 连网格外扩一格都不碰，则不可能与任何甲片相交。
    const double margin = m_cellSize;
    if (segMaxX < static_cast<double>(m_min.x) - margin
        || segMinX > static_cast<double>(m_max.x) + margin
        || segMaxY < static_cast<double>(m_min.y) - margin
        || segMinY > static_cast<double>(m_max.y) + margin)
        return;

    ++m_stamp;
    if (m_stamp == 0) {
        std::fill(m_seen.begin(), m_seen.end(), 0);
        m_stamp = 1;
    }

    auto visit = [&](long long cx, long long cy) {
        if (cx < 0 || cx >= m_cols || cy < 0 || cy >= m_rows) return;
        for (int idx : m_cells[static_cast<std::size_t>(cy) * m_cols + static_cast<int>(cx)]) {
            if (m_seen[idx] == m_stamp) continue;
            m_seen[idx] = m_stamp;
            out.push_back(idx);
        }
    };

    const double dx = bx - ax, dy = by - ay;
    if (dx == 0.0 && dy == 0.0) {
        visit(cellCoord(ax, m_min.x, m_cellSize), cellCoord(ay, m_min.y, m_cellSize));
    } else {
        long long ix = cellCoord(ax, m_min.x, m_cellSize);
        long long iy = cellCoord(ay, m_min.y, m_cellSize);
        const long long ex = cellCoord(bx, m_min.x, m_cellSize);
        const long long ey = cellCoord(by, m_min.y, m_cellSize);
        const int stepX = (dx > 0.0) ? 1 : (dx < 0.0 ? -1 : 0);
        const int stepY = (dy > 0.0) ? 1 : (dy < 0.0 ? -1 : 0);
        const double inf = std::numeric_limits<double>::infinity();
        double tMaxX = inf, tMaxY = inf;
        double tDeltaX = inf, tDeltaY = inf;
        if (stepX != 0) {
            const double boundaryX = m_min.x + (ix + (stepX > 0 ? 1 : 0)) * static_cast<double>(m_cellSize);
            tMaxX = (boundaryX - ax) / dx;
            tDeltaX = m_cellSize / std::abs(dx);
        }
        if (stepY != 0) {
            const double boundaryY = m_min.y + (iy + (stepY > 0 ? 1 : 0)) * static_cast<double>(m_cellSize);
            tMaxY = (boundaryY - ay) / dy;
            tDeltaY = m_cellSize / std::abs(dy);
        }

        const long long guard = std::llabs(ex - ix) + std::llabs(ey - iy) + 4;
        for (long long it = 0; it < guard; ++it) {
            visit(ix, iy);
            if (ix == ex && iy == ey) break;
            if (tMaxX < tMaxY) {
                ix += stepX;
                tMaxX += tDeltaX;
            } else if (tMaxY < tMaxX) {
                iy += stepY;
                tMaxY += tDeltaY;
            } else {
                // 恰好穿格角：两侧邻格一并覆盖，再进对角格（闭合边界保守）。
                if (stepX != 0) visit(ix + stepX, iy);
                if (stepY != 0) visit(ix, iy + stepY);
                ix += stepX;
                iy += stepY;
                tMaxX += tDeltaX;
                tMaxY += tDeltaY;
            }
        }
        visit(ex, ey);
    }

    std::sort(out.begin(), out.end());
}
