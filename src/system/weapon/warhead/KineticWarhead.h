#pragma once
#include "../../../contract/Material.h"
#include "Warhead.h"

// ============================================================
// KineticWarhead — 动能战斗部（拦截器用）
// ============================================================
// 无爆炸效果。伤害全部来自动能撞击。
// 投射物模型: 钢质圆柱, 直径 = 导弹 bodyWidth, 长度由质量反推。
// ============================================================

class KineticWarhead : public Warhead {
public:
    // 战斗部只提供质量 + 材料（密度）。碰撞宽度 = 弹体宽(bodyWidth/2)，
    // 有效厚度由"当前总质量/(截面积·密度)"在命中时反推（发射方设定）。
    KineticWarhead(const Material* mat, float mass_kg) {
        this->mass_kg = mass_kg;
        projMaterial = mat;
    }

    // 动能战斗部不引爆、无视听。伤害全走碰炸蜕皮管线（近炸判定据 isKinetic 跳过动能）。
    void detonate(const DetonationContext& ctx) const override {};

    const char* getName() const override { return "Kinetic"; }
    bool isKinetic() const override { return true; }
    const Material* projectileMaterial() const override { return projMaterial; }

    // ── 投射物材料 (供碰撞系统 crater 计算, 密度) ──
    const Material* projMaterial = &Materials::STEEL;
};
