#pragma once
#include "../../armor/Material.h"
#include "Warhead.h"

// ============================================================
// KineticWarhead — 动能战斗部（拦截器用）
// ============================================================
// 无爆炸效果。伤害全部来自动能撞击。
// 投射物模型: 钢质圆柱, 直径 = 导弹 bodyWidth, 长度由质量反推。
// ============================================================

class KineticWarhead : public Warhead {
public:
    // 构造时指定几何; mass 自动推导
    KineticWarhead(const Material* mat, float radius_m, float length_m) {
        this->mass_kg = mat->density * 3.14159265f
                      * radius_m * radius_m * length_m;
        projMaterial = mat;
        projRadius_m = radius_m;
        projLength_m = length_m;
    }

    // 动能战斗部不爆炸 — 返回微小视觉标记
    warHeadExplosion detonate(const DetonationContext& ctx) const override;

    const char* getName() const override { return "Kinetic"; }
    bool isKinetic() const override { return true; }

    // ── 投射物几何 (供碰撞系统 crater 计算) ──
    const Material* projMaterial = &Materials::STEEL;
    float projRadius_m = 0.10f;
    float projLength_m = 0.02f;
};
