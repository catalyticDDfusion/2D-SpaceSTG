#pragma once
#include "Material.h"
#include <SFML/Graphics.hpp>
#include <vector>
#include <string>
#include <algorithm>
#include <cmath>

// ============================================================
// ArmorPlate.h — 装甲数据结构
// ============================================================

// ---- 模块形状 ----
enum class ModuleShape { Rect, Trap, Oct };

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

// ---- 模块健康状态 (受损 / 完全摧毁) ----
enum class ModuleHealth : uint8_t {
    HEALTHY   = 0,  // 完好
    DAMAGED   = 1,  // 受损: 功能降级 (未来)
    DESTROYED = 2,  // 完全摧毁: 功能停止
};

// ============================================================
// ModuleDef — 内部模块定义
// ============================================================
struct ModuleDef {
    std::string name;
    sf::Color   color      = sf::Color::White;
    ModuleType  type       = ModuleType::Structure;
    ModuleHealth health    = ModuleHealth::HEALTHY;
    bool        canCookoff = false;  // 殉爆: 损坏后连带摧毁所有同模块甲片
};

// ============================================================
// BlockInfo — 甲块 (来自 addon/new.cpp 的 armorBlock)
// ============================================================
struct BlockInfo {
    // 正/背面累计扣除厚度 (m)。两几何面由甲片法线定义;
    // 弹丸来向决定角色: 入口面=挖坑(crater), 出口面=崩落(spall)。
    float frontErosion_m = 0.f;
    float backErosion_m  = 0.f;
    bool  destroyed = false;

    // 剩余厚度 = 原始板厚 − 两面累计扣除 (总厚度 − 两侧)
    float remaining_m(float originalThickness) const {
        return originalThickness - frontErosion_m - backErosion_m;
    }
};

// ============================================================
// ArmorPlate — 单个甲片 (本地坐标线段)
// ============================================================
struct ArmorPlate {
    sf::Vector2f localA, localB;   // 本地坐标端点
    const Material* material = &Materials::STEEL;
    int   layerId     = -1;        // 所属层索引
    int   moduleId    = -1;        // -1=外壳, >=0=模块
    float length      = 0.f;       // |localB - localA| 边长

    // ── 甲块系统 ──
    std::vector<BlockInfo> blocks;          // 动态甲块数组
    float blockWidth_m      = 0.f;          // 甲块宽度 (m)
    float originalThickness_m = 0.f;        // 原始板厚 (m), 用于 crater 深度判断

    bool IsDestroyed() const {
        if (!blocks.empty()) {
            int n = 0;
            for (const auto& b : blocks)
                if (b.destroyed) ++n;
            // >75% 甲块损伤(向下取整) → 甲片判定为死
            if (n > static_cast<int>(blocks.size()) * 3 / 4) return true;
        }
        return false;
    }

    // ── 查询命中点处甲块当前剩余厚度 = 原始板厚 − 正/背面扣除 (来自 addon/new.cpp 的 getBlockThickness) ──
    float GetBlockThicknessAt(sf::Vector2f localPoint) const {
        if (blocks.empty()) return originalThickness_m;
        sf::Vector2f segDir = localB - localA;
        float segLen2 = segDir.x * segDir.x + segDir.y * segDir.y;
        if (segLen2 < 1e-12f) return 0.f;
        float tHit = ((localPoint.x - localA.x) * segDir.x +
                      (localPoint.y - localA.y) * segDir.y) / segLen2;
        float hitDist = std::clamp(tHit, 0.f, 1.f) * length;
        int idx = static_cast<int>(std::floor(hitDist / blockWidth_m));
        if (idx < 0) idx = 0;
        if (idx >= static_cast<int>(blocks.size())) idx = static_cast<int>(blocks.size()) - 1;
        return blocks[idx].remaining_m(originalThickness_m);
    }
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
    const Material* material = &Materials::STEEL;  // 模块专用材料
    float thickness = 0.1f;   // 模块专用厚度 (m)
    sf::Color color;
    ModuleType type = ModuleType::Structure;
};
