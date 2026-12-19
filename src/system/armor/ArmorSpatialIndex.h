#pragma once
#include <SFML/System/Vector2.hpp>
#include <cstddef>
#include <cstdint>
#include <vector>

struct ArmorPlate;

// ============================================================
// ArmorSpatialIndex — 装甲本地坐标的甲片均匀网格
// ============================================================
// 每片甲按本地 AABB 插入所覆盖的全部格子；查询时沿本地扫掠线段做
// 2D 网格 DDA，只收集路径经过格子里的甲片。返回的是保守超集
// （升序、无重复），最终仍由 LineSegmentIntersect 精确确认。
class ArmorSpatialIndex {
public:
    void clear();
    void build(const std::vector<ArmorPlate>& plates);
    void collectCandidates(sf::Vector2f localStart, sf::Vector2f localEnd,
                           std::vector<int>& out);

private:
    sf::Vector2f m_min{}, m_max{};
    int m_cols = 0;
    int m_rows = 0;
    float m_cellSize = 0.f;
    std::size_t m_plateCount = 0;
    bool m_valid = false;   // 网格不可用时回退为返回全部甲片
    std::vector<std::vector<int>> m_cells;
    std::vector<std::uint32_t> m_seen;
    std::uint32_t m_stamp = 0;
};
