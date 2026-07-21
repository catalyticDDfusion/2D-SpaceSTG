#pragma once
#include "ArmorMaterial.h"
#include <SFML/Graphics.hpp>
#include <vector>
#include <string>

// ============================================================
// ArmorPlate.h — 装甲数据结构的声明
// ============================================================
// ModuleDef, ArmorPlate, HullSection, ModuleSpec
// 纯数据结构, 供 ArmorLayer 和 ArmorSystem 使用
// ============================================================

// ---- 模块形状 ----
enum class ModuleShape { Rect, Trap };

// ---- 模块类型 (死亡判定用) ----
enum class ModuleType : uint8_t {
    Structure    = 0,  // 结构件 — 不影响死亡判定
    Attack       = 1,  // 攻击 — 主炮/CIWS/导弹发射器
    PowerGen     = 2,  // 发电 — 反应堆
    PowerStorage = 3,  // 储能 — 氘罐/电池
    Crew         = 4,  // 乘员舱 — 玩家死亡条件
    Propulsion   = 5,  // 推进 — 喷管
    Ammo         = 6,  // 弹药库 — 辅助，非直接致死
};

// ============================================================
// ModuleDef — 内部模块定义
// ============================================================
struct ModuleDef {
    std::string name;
    sf::Color   color      = sf::Color::White;
    ModuleType  type       = ModuleType::Structure;
    bool        destroyed  = false;
    bool        canCookoff = false;  // 殉爆: 损坏后连带摧毁所有同模块甲片
};

// ============================================================
// ArmorPlate — 单个甲片 (本地坐标线段)
// ============================================================
struct ArmorPlate {
    sf::Vector2f localA, localB;   // 本地坐标端点
    const ArmorScheme* scheme = &ArmorSchemes::CC_COMPOSITE;
    float energy      = 100.f;     // 当前能量容量 (MJ)
    float maxEnergy   = 100.f;     // 临界能量 (MJ)
    float toughness   = 1.0f;      // 韧性比率 0~1
    float maxImpulse  = 100.f;     // 临界冲量 (kN·s)
    int   layerId     = -1;        // 所属层索引
    int   moduleId    = -1;        // -1=外壳, >=0=模块
    float length      = 0.f;       // |localB - localA| 边长, 用于粒子散布
    float pendingImpulse_Ns = 0.f; // 帧内累计冲量 (延迟结算)

    bool IsDestroyed() const { return energy <= 0.f; }
};

// ============================================================
// 声明式舰船配置结构
// ============================================================
struct HullSection {
    float yStart, yEnd;       // 纵向范围 (船头=负)
    float wStart, wEnd;       // 半宽范围
    int   segments;           // 该段多边形边数
};

struct ModuleSpec {
    const char* name;
    ModuleShape shape;
    float cx, cy;             // 中心 (本地坐标)
    float hw, hh;             // 半宽, 半高 (或梯形顶部半宽/半高)
    float bottomHW = 0;       // 梯形底部半宽 (Rect=0)
    const ArmorScheme* scheme;  // 模块专用材料 (独立, 不继承外层)
    float thickness = 0.1f;     // 模块专用厚度 (m)
    sf::Color color;
    ModuleType type = ModuleType::Structure;
};
