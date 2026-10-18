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

// ── 破甲阈值 (单一真源) ──
//   「算法」只有一套：单甲片 DestroyedRatio() 超过所属模块类型的阈值 → 该模块失效
//   （ArmorSystem::IsPlateFatalToModule；被命中路径 / CrumplePlate / FlushFrameImpulse 共用）。
//   各类模块只是取不同的数（每类一个独立旋钮，便于单独调）：
inline float FragileBreachThreshold()     { return 0.05f; }  // 反应堆(PowerGen)：等离子体系统, 破甲即失效
inline float TankBreachThreshold()        { return 0.20f; }  // 储罐(PowerStorage)：破甲一成即泄漏
// ★ 2026-09-26：储罐阈值 0.10 → 0.20（上面旧注释"一成"已作废，现为两成；旧注释保留不改）。
//   喷管 NozzleBreachThreshold 仍是独立的 0.10，未受影响。
inline float NozzleBreachThreshold()      { return 0.10f; }  // 喷管(Propulsion)：与储罐同档
inline float SolidModuleBreachThreshold() { return 0.50f; }  // 实体结构模块：装甲被打掉一半才失效

// ── 完好模块的后效吸收 (2026-09-26 用户定) ──
//   命中一个【尚未损毁】的模块甲片时，该模块的实体把后效吃掉这个比例：
//     ① 弹丸本体不穿透（就地定格在中弹点，不再处理本帧更靠后的甲片）
//     ② 向内飞的后效数量 ×(1 − 本值)：崩落 spall + 穿透后的后向 ejecta
//   不削的：前向 ejecta（反弹回射击者）、模块甲片自身的 crater/spall 侵蚀
//   （否则模块永远打不烂）；外壳层(moduleId<0) 与导弹装甲不受影响。
//   单卷旋钮：1 = 全吸收，0 = 与旧行为一致。
inline float IntactModuleAbsorbFrac() { return 0.8f; }

// ── 模块脆弱度: 单甲片击穿比例超过此阈值 → 摧毁所属模块 ──
inline float ModuleBreachThreshold(ModuleType type) {
    switch (type) {
        case ModuleType::PowerStorage:   // 储罐
            return TankBreachThreshold();
        case ModuleType::Propulsion:     // 喷管
            return NozzleBreachThreshold();
        case ModuleType::PowerGen:       // 反应堆
            return FragileBreachThreshold();
        default:                          // Attack 火炮/CIWS/发射管, Ammo, Crew, Structure…
            return SolidModuleBreachThreshold();
    }
}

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
    float temperature = 293.f;   // 块级温度 (K)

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

    // ★ 已毁块计数缓存（唯一真源仍是 blocks[i].destroyed）。
    //   IsDestroyed()/DestroyedRatio() 被放在「每射线 × 每甲片」与「每子弹 × 每甲片」
    //   的内层循环里（尾焰每帧可达 ~1000 射线 × ~200 甲片，B≈100）→ 若每次遍历
    //   blocks 就是 O(P·B)，实测是卡顿的主导项。改为 O(1) 后同样算术、逐位等价。
    //   必须同步维护的 4 个写入点（全在 ArmorSystem.cpp）：
    //     CrumplePlate / AccumulateDamage / applyFaceProfile / Reset
    int destroyedBlocks = 0;

    // ── 船-船碰撞韧性: 撞击命中减 1, ≤0 → 整板塌 (毁块 → 从碰撞/渲染移除)。Player=1, Enemy=10 ──
    int collisionHealth = 0;

    // ── 核爆气化冲量（X 射线烧蚀路径）：每 tick 累计器，结算后由
    //   ArmorSystem::FlushNukeImpulse 传出并清零。 ──
    float        nukeEnergyAcc_J   = 0.f;   // 本 tick 累计沉积能量 (J)
    float        nukeImpulseAcc_Ns = 0.f;   // 甲片/船体冲量 (N·s；气体按 0.1/0.5 份额，核爆全额)
    // 核爆超压途径的累计冲量：气体只有全额 ≥100kN·s 才累进（省算力）；
    //   核爆 DepositNuke 全额累进。与 nukeImpulseAcc 分开，互不截断。
    float        nukeOverpressureAcc_Ns = 0.f;
    sf::Vector2f nukeNormal{1.f, 0.f};      // 冲量方向 = 背离爆心（沿射线传播方向；推船方向）
    sf::Vector2f nukeHitPoint{};            // 作用点（最新命中点，世界系；角冲量力臂）
    float        maxTemperature = 293.f;    // 甲片最高块温（渲染黑体色用，UpdateThermal 维护）

    // ── destroyed 块占比 (0..1): 提取供 IsDestroyed / GetPlateColor / 模块阈值共用 ──
    //   O(1)：读缓存计数，不再遍历 blocks（见 destroyedBlocks 注释）
    float DestroyedRatio() const {
        if (blocks.empty()) return 0.f;
        return static_cast<float>(destroyedBlocks) / static_cast<float>(blocks.size());
    }

    // ── 甲片摧毁阈值 (>75% 块): 超过 → 整板 alpha=0 且不参与碰撞 ──
    //   (与旧 `n > blocks*3/4` 逐位等价)
    bool IsDestroyed() const {
        return DestroyedRatio() > 0.75f;
    }

    // 命中点 → 甲块索引（供块级温度/剥蚀定位）
    int GetBlockIndexAt(sf::Vector2f localPoint) const {
        if (blocks.empty()) return -1;
        sf::Vector2f segDir = localB - localA;
        float segLen2 = segDir.x * segDir.x + segDir.y * segDir.y;
        if (segLen2 < 1e-12f) return 0;
        float tHit = ((localPoint.x - localA.x) * segDir.x +
                      (localPoint.y - localA.y) * segDir.y) / segLen2;
        float hitDist = std::clamp(tHit, 0.f, 1.f) * length;
        int idx = static_cast<int>(std::floor(hitDist / blockWidth_m));
        if (idx < 0) idx = 0;
        if (idx >= static_cast<int>(blocks.size())) idx = static_cast<int>(blocks.size()) - 1;
        return idx;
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
    float wStart, wEnd;       // 全宽范围 (BuildHull 取半宽 ±w/2 生成左右侧缘板)
    // segments 不配置：BuildHull 按装配时注入的段长（全船统一 1m）向上取整推导。
    //   零高段（yStart==yEnd）= 横向截面：生成一条水平甲片（跨度 ±max(wStart,wEnd)/2，
    //   按 armorSegmentLen 细分），用于表达平头/平尾/水平切面，不再是两根零长侧腿。
    //   尖头由侧腿随宽度收敛到 0 自然成形，无需零高段。尾部默认不封口（喷管/排气/尾焰需开口）。
};

struct ModuleSpec {
    const char* name = nullptr;   // 显示名（功能标签）。可自由改、允许重复、允许为空（显示处回落 id）。
    const char* id = nullptr;     // ★ 稳定唯一标识 —— 挂载引用键 / 定义文件名主干。
                                  //   与 name 解耦：改 name 不动 id，引用不会断。
                                  //   空则回退文件名主干（ModuleRegistry::ensureLoaded 回填）。
    ModuleShape shape;
    float cx, cy;             // 中心 (本地坐标) — 也是旋转枢轴
    float rotation_deg = 0.f; // 安装朝向: 取舰首(-y)为 0°、顺时针为正。
                              //   绕模块自身中心(cx,cy)刚体旋转整个形状;
                              //   0 = 不旋转 (= 现有数据逐点一致, 中心不漂移)。★ 除法线外, 角点原地转, 形状不变形。
    float hw, hh;             // 半宽, 半高 (或梯形顶部半宽/半高)
    float bottomHW = 0;       // 梯形底部半宽 (Rect=0)
    const Material* material = &Materials::STEEL;  // 模块专用材料
    float thickness = 0.1f;   // 模块专用厚度 (m)
    sf::Color color;
    ModuleType type = ModuleType::Structure;
};
