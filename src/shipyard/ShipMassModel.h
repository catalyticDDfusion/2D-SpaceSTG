#pragma once
#include "ShipConfig.h"
#include <SFML/System/Vector2.hpp>

// ============================================================
// ShipMassModel — 舰船质量模型（结构部分）
// ============================================================
// 只收权威量（质量 kg / 位置 m），不收充满率等无因次比值；燃料由调用方按存活罐
// 现算后整包传入（FluidSystem::getMassAggregate）—— 罐被毁则质量与位置同步消失。
// 结构质量不存档于此：build() 返回 → 调用方存 Body::dryMass → evaluate() 传回。
//
// 刚体叠加（结构 s + 燃料 f）：
//   M = M_s + M_f ；C = (M_s·C_s + M_f·C_f) / M
//   I = I_s + I_f + M_s·|C_s−C|² + M_f·|C_f−C|²   （平行轴）
//
// 模块（非储罐）目前只有位置没有质量（未来加模块质量时在此扩展）。
// "干质量"(ShipDryMassKg) 概念已退役，结构质量由本模型推导。
// ============================================================
struct ShipMassModel {
    // ── 结构质量属性（build 一次成型；不随损伤/燃料变化）──
    sf::Vector2f comLocal{0.f, 0.f};     // 结构质心相对原点偏移（本地坐标）
    float        I_dry = 0.f;            // 结构绕 comLocal 的转动惯量 (kg·m²)

    // 合成结果（质心 / 绕质心惯量）—— 总质量 = structuralMass + fuelMass（调用方已持两分量）
    struct MassProperties {
        sf::Vector2f com{0.f, 0.f};
        float        inertia = 0.f;
    };

    // 从 ShipConfig 构建（只算结构）→ 返回结构质量 (kg)，由调用方存入 Body::dryMass
    float build(const ShipConfig& cfg) {
        float structuralMass = 0.f;
        I_dry = 0.f;
        comLocal = {0.f, 0.f};

        // ── 装甲段：质量 + 位置 + 自转惯量 ──
        for (const auto& layer : cfg.layers) {
            for (const auto& s : layer.hullSections) {
                // 段质量（唯一实现见 ArmorSectionMassKg）
                const float m = ArmorSectionMassKg(s, layer.material, layer.thickness_m);
                if (m <= 0.f) continue;                        // 零高段（平头/封口）无质量
                const float cy   = (s.yStart + s.yEnd) * 0.5f;  // 段质心 y（船轴对称 → x=0）
                const float avgW = (s.wStart + s.wEnd) * 0.5f;  // 平均全宽
                structuralMass += m;
                comLocal.y += m * cy;                           // x 保持 0（对称）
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
        return structuralMass;
    }

    // 每帧：整包传入（结构质量 + 存活燃料权威量）→ 合成质心、绕质心惯量（只做刚体叠加）
    MassProperties evaluate(float structuralMass, float fuelMass, sf::Vector2f fuelCentroid,
                            float fuelInertiaAboutOwnCentroid) const {
        MassProperties out;
        const float M = structuralMass + fuelMass;
        if (M <= 1e-9f) return out;                  // 无质量：com 全零 / inertia 0
        // 质心合成
        out.com = (structuralMass * comLocal + fuelMass * fuelCentroid) / M;
        // 平行轴合成（结构 + 燃料各视为一块刚体）
        const float d1x = comLocal.x     - out.com.x, d1y = comLocal.y     - out.com.y;
        const float d2x = fuelCentroid.x - out.com.x, d2y = fuelCentroid.y - out.com.y;
        out.inertia = I_dry + fuelInertiaAboutOwnCentroid
                    + structuralMass * (d1x * d1x + d1y * d1y)
                    + fuelMass       * (d2x * d2x + d2y * d2y);
        if (out.inertia < 0.f) out.inertia = 0.f;
        return out;
    }
};
