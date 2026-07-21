#include "ArmorMaterial.h"
#include "ArmorPlate.h"
#include <cmath>

// ============================================================
// ApplyDamageToPlate — 双轨伤害结算 (全局函数)
// ============================================================

bool ApplyDamageToPlate(ArmorPlate& plate, const DamagePacket& dmg) {
    // ---- Step 1: 能量结算 ----
    float eAbsorbed, bonusI;
    if (dmg.type != DT_Kinetic) {
        eAbsorbed = dmg.energy_J * (1.f - plate.scheme->thermalResist);
        bonusI    = eAbsorbed * plate.scheme->kConvert;  // 热→冲量转换
    } else {
        eAbsorbed = dmg.energy_J;
        bonusI    = 0.f;
    }

    if (eAbsorbed > 0.f) {
        plate.energy -= eAbsorbed;
        if (plate.energy <= 0.f) {
            plate.energy    = 0.f;
            plate.toughness = 0.f;
            return true;
        }
    }

    // ---- Step 2: 冲量结算 (非线性三区间) ----
    float I_total = dmg.impulse_Ns + bonusI;
    if (I_total <= 0.f) {
        // 无冲量，平缓后返回
        float hpRatio = plate.energy / plate.maxEnergy;
        if (hpRatio < plate.toughness)
            plate.toughness = hpRatio;
        return false;
    }

    float ignoreLo  = IMPULSE_IGNORE_THRESH  * plate.maxImpulse;
    float shatterHi = IMPULSE_SHATTER_THRESH * plate.maxImpulse;

    if (I_total > shatterHi) {
        // 直接破碎
        plate.energy    = 0.f;
        plate.toughness = 0.f;
        return true;
    } else if (I_total > ignoreLo) {
        // 适中: 降低韧性
        float ratio   = (I_total - ignoreLo) / (shatterHi - ignoreLo);
        const float degradeRate = 0.3f;
        plate.toughness -= ratio * degradeRate;
        if (plate.toughness < 0.f) plate.toughness = 0.f;
    }
    // else I_total < ignoreLo: 忽略

    // ---- Step 3: 平缓 ----
    float hpRatio = plate.energy / plate.maxEnergy;
    if (hpRatio < plate.toughness)
        plate.toughness = hpRatio;

    return false;
}
