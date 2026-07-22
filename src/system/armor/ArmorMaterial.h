#pragma once
#include <SFML/System/Vector2.hpp>
#include <cstdint>
#include <cmath>

// ============================================================
// ArmorMaterial.h — 装甲方案数据 & 伤害包
// ============================================================
// 所有伤害以焦耳(J)和牛·秒(N·s)计量。
// 装甲方案为已复合的最终参数，开箱即用。
// ============================================================

// ---- 伤害类型 ----
enum DamageType : uint8_t {
    DT_Kinetic = 0,  // 动能 (子弹/碰撞)
    DT_Exhaust = 1,  // 尾焰热辐射
    DT_Nuke    = 2,  // 核弹 (X射线热能 + 等离子动能)
};

// ---- 装甲方案（预复合）----
struct ArmorScheme {
    const char* name;
    float density;          // kg/m³
    float eFail;            // MJ/kg  结构失效能量
    float vSpall;           // m/s    层裂临界速度
    float thermalResist;    // 0~1    热抗性
    float kConvert;         // N·s/J  热→冲量转换系数
    int   armorGrade;       // 1~5    穿透等级
};

namespace ArmorSchemes {
    inline constexpr ArmorScheme CC_COMPOSITE{
        "C-C复合甲",  1700, 2.5f, 55.f, 0.20f, 1.2e-4f, 2
    };
    inline constexpr ArmorScheme CERAMIC{
        "陶瓷复合甲", 2200, 2.0f, 48.f, 0.f, 0.8e-4f, 3
    };
    inline constexpr ArmorScheme ARAMID{
        "芳纶层压甲", 1350, 3.5f, 78.f, -0.5f, 0.5e-4f, 1
    };
    inline constexpr ArmorScheme STEEL_COMPOSITE{
        "钢复合甲",   6000, 1.0f, 42.f, -1., 1.0e-4f, 2
    };
    inline constexpr ArmorScheme ALUMINUM{
        "铝合金甲",   2500, 1.2f, 52.f, -2.f, 0.6e-4f, 1
    };
}

// ---- 伤害包 ----
struct DamagePacket {
    float      energy_J   = 0.f;        // 沉积能量 (J)
    float      impulse_Ns = 0.f;        // 冲量 (N·s)
    DamageType type       = DT_Kinetic; // 伤害来源+机制

    static DamagePacket Kinetic(float joules, float imp) {
        return {joules, imp, DT_Kinetic};
    }
    static DamagePacket Exhaust(float joules) {
        return {joules, 0.f, DT_Exhaust};
    }
    static DamagePacket Nuke(float joules, float imp) {
        return {joules, imp, DT_Nuke};
    }
};

// ---- 冲量阈值 (占总 I_max 的比例) ----
constexpr float IMPULSE_IGNORE_THRESH  = 0.05f;  // < 5%: 忽略
constexpr float IMPULSE_SHATTER_THRESH = 0.80f;  // > 80%: 直接破碎

// ---- 前向声明 ----
struct ArmorPlate;

/// 对单块甲片结算伤害 (能量 + 冲量双轨)
/// @return true 如果甲片损毁
bool ApplyDamageToPlate(ArmorPlate& plate, const DamagePacket& dmg);

// ---- 动能碰撞重载：传入物理量，甲片内部计算相对速度 ----
inline void ApplyDamageToPlate(ArmorPlate& plate, float mass_kg,
                                sf::Vector2f projVel, sf::Vector2f armorVel) {
    sf::Vector2f relVel = projVel - armorVel;
    float relSpeed = std::sqrt(relVel.x * relVel.x + relVel.y * relVel.y);
    float ke  = 0.5f * mass_kg * relSpeed * relSpeed;
    float imp = mass_kg * relSpeed;
    ApplyDamageToPlate(plate, DamagePacket::Kinetic(ke, imp));
}
