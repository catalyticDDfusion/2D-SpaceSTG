#pragma once
#include "ShipConfig.h"
#include <SFML/System/Vector2.hpp>

// ============================================================
// ShipMassModel — 舰船质量模型（结构部分）
// ============================================================
// 结构质量不存档于此：build() 返回 → 调用方存 Body::dryMass → evaluate() 传回。
// 燃料由调用方按存活罐现算后整包传入（FluidSystem::getMassAggregate）。
//
// 刚体叠加（结构 s + 燃料 f）：
//   M = M_s + M_f ；C = (M_s·C_s + M_f·C_f) / M
//   I = I_s + I_f + M_s·|C_s−C|² + M_f·|C_f−C|²   （平行轴）
//
// ★ 结构质量的唯一真源 = 船壳甲片表（不是声明段）：每片 = 片中点处点质量，I = Σ m·|c|²。
//   模块甲片不计（模块壳只有位置）。"干质量"概念已退役。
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

    // 从船壳甲片表构建结构质量/质心/惯量 → 返回结构质量 (kg)，由调用方存入 Body::dryMass。
    // 每片 = 点质量（面积×厚度×密度，质心取片中点）；moduleId ≥ 0 的模块甲片跳过。
    // residualMass_kg = 未建模结构残余，按"原点处点质量"加性计入（无自身惯量项）。
    float build(const std::vector<ArmorPlate>& plates, float residualMass_kg) {
        float M = 0.f, Iorigin = 0.f, cx = 0.f, cy = 0.f;

        for (const auto& p : plates) {
            if (p.moduleId >= 0) continue;   // 模块甲片无质量
            const float m = ArmorPlateMassKg(p);
            if (m <= 0.f) continue;          // 轴心片（平均半径为 0）无质量
            const sf::Vector2f c{(p.localA.x + p.localB.x) * 0.5f,   // 甲片质心 = 线段中点
                                 (p.localA.y + p.localB.y) * 0.5f};
            M       += m;
            cx      += m * c.x;
            cy      += m * c.y;
            Iorigin += m * (c.x * c.x + c.y * c.y);   // 绕原点
        }

        M += residualMass_kg;

        if (M > 1e-9f) {
            comLocal = {cx / M, cy / M};
            // 平行轴反向：绕原点 → 绕质心（减 M·d²）
            I_dry = Iorigin - M * (comLocal.x * comLocal.x + comLocal.y * comLocal.y);
        } else {
            comLocal = {0.f, 0.f};
            I_dry = 0.f;
        }
        if (I_dry < 0.f) I_dry = 0.f;
        return M;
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
