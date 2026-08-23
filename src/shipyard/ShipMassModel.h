#pragma once
#include "ShipConfig.h"
#include <SFML/System/Vector2.hpp>
#include <algorithm>

// ============================================================
// ShipMassModel — 舰船质量模型（唯一质量真相来源）
// ============================================================
// 质心 + 转动惯量只来源于"有质量的东西"：
//   - 装甲段（材料密度 × 梯形面积 × 厚度）→ 质量 + 位置 + 自转惯量
//   - 结构残余 structureMass_kg（手动旋钮，默认 0）→ 原点点质量
//   - 燃料（储罐容量，随消耗 frac 变化）→ 储罐位置分布
// 模块（非储罐）目前只有位置没有质量（未来加模块质量时在此扩展）。
// "干质量"(ShipDryMassKg) 概念已退役，结构质量由本模型推导。
// build() 纯静态（不依赖装甲损伤状态）；evaluate(fuelFrac) 每帧调用，
// 因燃料消耗实时移动质心 / 降低转动惯量。
// ============================================================
struct ShipMassModel {
    float        structuralMass = 0.f;      // 装甲 + 结构残余（非燃料质量）(kg)
    float        fuelCapacity   = 0.f;      // 全部储罐总容量 (kg)
    sf::Vector2f fuelCentroid{0.f, 0.f};    // 燃料质量质心（本地坐标）
    sf::Vector2f comLocal{0.f, 0.f};        // 干态质心相对原点偏移（本地坐标）
    float        I_dry = 0.f;               // 干态绕 comLocal 的转动惯量 (kg·m²)

    // 从 ShipConfig 构建
    void build(const ShipConfig& cfg) {
        structuralMass = 0.f;
        I_dry = 0.f;
        comLocal = {0.f, 0.f};

        // ── 装甲段：质量 + 位置 + 自转惯量 ──
        for (const auto& layer : cfg.layers) {
            const float rho = (layer.material && layer.material->density > 0.f)
                                  ? layer.material->density : 7800.f;
            for (const auto& s : layer.hullSections) {
                const float area = (s.wStart + s.wEnd) * 0.5f * (s.yEnd - s.yStart);
                if (area <= 0.f) continue;                 // 零高段（平头/封口）无质量
                const float m   = area * layer.thickness_m * rho;
                const float cy  = (s.yStart + s.yEnd) * 0.5f;   // 段质心 y（船轴对称 → x=0）
                const float avgW = (s.wStart + s.wEnd) * 0.5f;  // 平均全宽
                structuralMass += m;
                comLocal.y += m * cy;                          // x 保持 0（对称）
                // 自转惯量：水平杆近似 m·W²/12，再平行轴到原点 +m·cy²
                I_dry += m * (avgW * avgW / 12.f) + m * (cy * cy);
            }
        }

        // ── 结构残余：原点点质量 ──
        structuralMass += cfg.structureMass_kg;

        // 装甲段质心归一；I_dry 由"绕原点"平移为"绕质心"（减 M·d²）
        if (structuralMass > 1e-9f) {
            comLocal.y /= structuralMass;
            const float dc = comLocal.x * comLocal.x + comLocal.y * comLocal.y;
            I_dry -= structuralMass * dc;
        }
        if (I_dry < 0.f) I_dry = 0.f;

        // ── 燃料：储罐容量 + 位置（与 ShipHardware 同用 TankCapacityKg 保证一致）──
        fuelCapacity = 0.f;
        fuelCentroid = {0.f, 0.f};
        for (const auto& m : cfg.modules) {
            if (m.role != ModuleRole::Tank) continue;
            const float cap = TankCapacityKg(m.geom.hw, m.geom.hh, m.tank.fluid);
            fuelCapacity += cap;
            fuelCentroid.x += cap * m.geom.cx;
            fuelCentroid.y += cap * m.geom.cy;
        }
        if (fuelCapacity > 1e-9f)
            fuelCentroid = fuelCentroid / fuelCapacity;
    }

    // 每帧：fuelFrac ∈ [0,1]（当前燃料总量 / 容量）→ 总质量、质心偏移、绕质心转动惯量
    void evaluate(float fuelFrac, float& outMass,
                  sf::Vector2f& outCom, float& outI) const {
        const float M_f = fuelCapacity * std::clamp(fuelFrac, 0.f, 1.f);
        outMass = structuralMass + M_f;
        if (outMass <= 1e-9f) {
            outCom = {0.f, 0.f};
            outI   = 0.f;
            return;
        }
        // 质心合成
        outCom = (structuralMass * comLocal + M_f * fuelCentroid) / outMass;
        // 平行轴合成（燃料视作点质量）
        const float d1x = comLocal.x     - outCom.x, d1y = comLocal.y     - outCom.y;
        const float d2x = fuelCentroid.x - outCom.x, d2y = fuelCentroid.y - outCom.y;
        outI = I_dry + structuralMass * (d1x * d1x + d1y * d1y)
                     + M_f           * (d2x * d2x + d2y * d2y);
        if (outI < 0.f) outI = 0.f;
    }
};
