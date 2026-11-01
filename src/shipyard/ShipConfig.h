#pragma once
#include "../contract/Material.h"      // Material, Materials
#include "core/Constants.h"                 // Const::PI
#include "../contract/ArmorPlate.h"    // ModuleSpec, HullPlateDef, ModuleShape, ModuleType
#include "../contract/AmmoType.h"     // AmmoType, AmmoSlot
#include "../contract/MissileAmmoType.h" // MissileAmmoType / MissileRole / Mission
#include "../contract/FluidType.h"          // FluidType
#include <vector>

// ============================================================
// ShipConfig v2 — 舰船配置（纯数据，单一事实源）
// ============================================================
// 所有参数收敛于此：船体、船壳层、设备模块（几何+角色+载荷）、
// 引擎、火控交战规则、操控手感。
// 装配器（ShipHardware::Build）根据它生成运行时子系统模块，
// 能力（ShipCapabilities）由 ShipHardware::DeriveInstalled 从模块清单推导。
// 设计文档: docs/shipconfig-v2.md
// ============================================================

// ── 模块角色：装配器据此实例化子系统 ──
enum class ModuleRole {
    Hull,        // 纯结构件：只有装甲，无子系统
    Gun,         // 火炮       → 生成 Gun
    Launcher,    // 发射管     → 生成 MissileLauncher（通用管，自取共享队列）
    Magazine,    // 弹药架     → 生成 MissileMagazine（弹药 + 战斗部 + 任务）
    Ciws,        // 近防炮台   → 生成 Ciws
    Tank,        // 流体储罐   → 生成 Tank 入 FluidSystem
    Engine,      // 引擎/反应堆 → PropulsionSystem 绑定（可摧毁）
    Nozzle,      // 尾焰锚点   → 记录身份，推进系统定位排焰
    Rcs,         // 姿控喷口   → 抽储罐工质（见 RcsDef）
    RailLauncher,// 倾斜发射架 → 生成 RailLauncher（炮塔瞄准，自带弹仓/装填）
};


// ── 炮 ──
struct GunDef {
    float cooldown_s   = 0.5f;

    float rotSpeed_dps        = 0.f;  // 旋转速度 (度/秒); 0 = 固定炮（只随船转,不主动追）
    float barrelLength_m      = 0.f;  // 炮管长度 (m) = 弹丸出膛的炮口偏移（视觉与出生点共用）
    float barrelRadius_m      = 0.f;  // 炮管半径/半宽 (m)
    float firingArcStart_deg  = 0.f;  // 射界起点 (相对炮台朝向, 度)
    float firingArcEnd_deg    = 0.f;  // 射界终点 (相对炮台朝向, 度)

    std::vector<AmmoSlot> slots;   // 弹种 + 容量
};

// ── 发射管（通用发射器：无任务/无弹架绑定，多管互为备份）──
// 任务与弹药架归属在 Magazine 模块；发射请求进共享双优先级队列
// （interceptorQueue 高优先 / asmQueue 低优先），任何存活管自取。
struct LauncherDef {
    float cooldown_s = 0.5f;
};

// ── 近防炮台 ──
struct CiwsDef {
    float cooldown_s    = 0.03f;
    float closingTime_s = 4.f;
    AmmoType ammo;
    int capacity = 0;

    float rotSpeed_dps        = 0.f;  // 旋转速度 (度/秒); 0 = 固定炮
    float barrelLength_m      = 0.f;  // 炮管长度 (m)
    float barrelRadius_m      = 0.f;  // 炮管半径/半宽 (m)
    float firingArcStart_deg  = 0.f;  // 射界起点 (相对炮台朝向, 度)
    float firingArcEnd_deg    = 0.f;  // 射界终点 (相对炮台朝向, 度)
};

inline constexpr int kTankRackMax = 4;

struct TankDef {
    FluidType fluid          = FluidType::Deut;
    // ★ 派生量：capacity = TankCapacityKg(hw, hh, fluid) × voidFactor，由 ShipHardware::Build / 编辑器回写。
    //   不参与文件读写（txt 里的 capacity 键会被忽略；容量由几何推导）。
    float     capacity_kg    = 0.f;
    int       priority       = 0;       // 0=优先消耗, 1=常规, 2=应急
    float     reserveFraction = 0.1f;   // 应急保留 = capacity × reserveFraction

    int   rack       = 1;
    // ★ 派生量：虚空容积系数 = RackVoidFactor(rack)，不落盘（同 capacity_kg 口径）。
    //   同一个外廓里塞 N 个罐，罐间/角落的"虚空"在 2D 排布里算不进去，用它补偿。
    float voidFactor = 1.f;
};

// ── 引擎 / 反应堆（★ 可摧毁：绑定该模块健康）──
struct EngineDef {
    enum class Type { None, Fusion, Chemical };
    Type type = Type::None;

    // Fusion（PropulsionSystem::init 消费）
    // ★ 派生量：reactorVolume_m3 = ReactorVolumeM3(hw)，由 ShipHardware::Build / 编辑器回写。
    //   不参与文件读写（txt 里的 reactorVolume 键会被忽略；容积由几何推导）。
    float reactorVolume_m3  = 0.f;
    float expansionRatio    = 0.f;

    // Chemical（推进剂由储罐提供，不在此声明）
    float maxThrust_N         = 0.f;
    float exhaustVelocity_mps = 0.f;

    float gimbalRate_dps  = 60.f;   // 偏转速率上限 (°/s)
    float gimbalLimit_deg = 30.f;   // 偏转半角上限 (°)，喷流可偏 ±该值
};

// 反应堆容积 (m³) = 以模块半宽(正方形半边长)为半径的球体积（唯一推导式；配置里没有该键）
inline float ReactorVolumeM3(float halfWidth) {
    const float r  = halfWidth;
    return (4.f/3.f)*Const::PI*r*r*r;
}

// ── 姿控喷口 RCS（★ 工质取自储罐，与引擎同源，不在这里声明推进剂）──
//   模块只回答"喷口怎么摆 + 单口多大力"；点火调度与施力由实体负责。
struct RcsDef {
    float thrustPerNozzle_N   = 0.f;   // 单喷口最大推力 (N)
    float exhaustVelocity_mps = 0.f;   // 排气速度 (m/s) → 质量流率 = F/Ve
    FluidType fluid = FluidType::H2O;  // 抽哪种工质（走 FluidSystem::draw）
    int   nozzleCount = 2;             // 喷口数量：1 / 2 / 3（方向见 RcsNozzleAngles_deg）
};

// 喷口数量 → 相对【模块局部 −y】的喷流(排气)方向角(度)，最多 3 个，返回个数。
//   1 → {0}            单口（轴向）
//   2 → {-90, +90}     一对反向侧喷
//   3 → {-90, 0, +90}  侧喷一对 + 轴向一口
// ★ 基准 = 【−y】（与 Nozzle 的 +y 相反），施力取反。轴向喷口力线过质心 ⇒ 力臂≈0，调度期被门控筛掉。
inline int RcsNozzleAngles_deg(int count, float out[3]) {
    if (count <= 1) { out[0] = 0.f; return 1; }
    out[0] = -90.f; out[1] = 90.f;
    if (count == 2) return 2;
    out[2] = 0.f; return 3;
}

// ── 弹药架（多槽混装：每槽 = 弹种引用 + 数量）──
// 弹种定义独立在 data/missiles/*.txt（全局 id），弹架只"选哪种弹 + 装几枚"。
// ★ 弹架不声明任务：任务归属是弹种的使用建议（MissileAmmoType::roles）；
//   容器不该有意图，它只回答"我装了什么弹"。
struct MagazineDef {
    bool canBeamRiding = false;   // 弹架支持驾束核弹（V 键意图）

    std::vector<const char*> candidates;

    // 弹架槽：引用一个全局弹种 id，装 count 枚
    // ★ 弹种的一切参数（导引率/引信/近炸距离/战斗部）都在弹种里，槽只"选哪种弹 + 装几枚"。
    struct Slot {
        const char*     missileId = nullptr;  // 引用的全局导弹 id（驻留舰船池）
        MissileAmmoType ammo;                 // 注册表解析拷贝（含 id 与弹头名；弹头表项由 Missile 发射时自取）
        int             count = 0;            // 装几枚
    };
    std::vector<Slot> slots;
};

// ── 倾斜发射架 ──
// 炮塔式发射架：瞄向目标（不预判）后沿导轨发射 1 枚导弹。
// 导轨矩形以模块中心为几何中心，前后各 railLength/2；弹从矩形前端出。
// 自带弹仓：tubesAcross × rows 发；管位按横向循环；打空后计时装填，只能整体补满。
struct RailLauncherDef {
    const char*     missileId = nullptr;   // 引用的全局导弹 id
    MissileAmmoType ammo;                  // 注册表解析拷贝（含弹头名）

    float cooldown_s     = 0.5f;   // 两发间隔
    float launchSpeed_mps = 0.f;   // 沿导轨赋予的初速（叠加母舰速度）
    float reloadTime_s   = 10.f;   // 打空后装填时间（占位默认值，待定）
    int   reloads         = 0;     // 允许的重装次数（不含初始一仓）；0 = 打完即尽

    int   tubesAcross = 8;         // 每行管数 = 管位循环周期
    int   rows        = 12;        // 每列排数；单仓弹量 = tubesAcross × rows

    float railLength_m    = 1.f;   // 矩形全长；模块中心是它的几何中心
    float railHalfWidth_m = 1.f;   // 导轨矩形半宽；管位横向均布在此宽度内

    float rotSpeed_dps       = 0.f;
    float firingArcStart_deg = 0.f;
    float firingArcEnd_deg   = 0.f;
};

// ── 火控 / 交战规则 ──
struct CombatDef {
    float phi              = 0.2f;   // 威胁判定角度 (rad)
    float ciwsMaxTime      = 4.f;    // CIWS 最大迎击时间 (s)

    float gunAlignTolerance_deg = 15.f;  // 主炮开火门控容差 ±deg (玩家 15 / 敌 5, 敌更严)

    int   asmSalvoCount    = 4;      // 对舰导弹批次发数

    int   maxBatchesPerShip  = 1;    // 单舰对单目标最大批次数
    int   maxBatchesGlobal   = 2;    // 全阵营对单目标最大批次数
    int   batchSize          = 2;    // 每批次拦截弹发数
};

// ── 操控手感（输入侧）──
struct ControlDef {
    float throttleMin   = 0.25f;
    float throttleMax   = 4.0f;
    float afterburnerMax = 1.0f;
};

// ════════════════════════════════════════════════════════════
// 配置侧模块记录（几何 + 健康 + 角色载荷）
// ════════════════════════════════════════════════════════════
struct ShipModule {
    ModuleSpec  geom;              // 几何 + 显示名（功能标签）+ ModuleType（死亡语义，原样）

    bool canCookoff = false;

    // 对称：构建时额外生成一份关于 x=0 的镜像实例（位置/朝向/射界镜像，两份各自独立）。
    // 只影响装配展开，不写入 cfg.modules 的展开表 —— 存档始终只存源模块。
    bool mirror = false;

    ModuleRole role = ModuleRole::Hull;
    GunDef       gun;       // role==Gun
    LauncherDef  launcher;  // role==Launcher
    MagazineDef  magazine;  // role==Magazine
    CiwsDef      ciws;      // role==Ciws
    RailLauncherDef rail;   // role==RailLauncher
    TankDef      tank;      // role==Tank
    EngineDef    engine;    // role==Engine
    RcsDef       rcs;       // role==Rcs
};

// ════════════════════════════════════════════════════════════
// 船壳层（纯几何，无角色）
// ════════════════════════════════════════════════════════════
struct HullLayerDef {
    const Material* material;
    float thickness_m;
    std::vector<HullPlateDef> plates;   // 存储甲片（每条可带 x=0 镜像）。Build 时切分成 ArmorPlate。
};

// ════════════════════════════════════════════════════════════
// ShipConfig — 顶层
// ════════════════════════════════════════════════════════════
struct ShipConfig {
    const char* name     = "Unnamed";
    const char* prefabId = "unnamed";

    // ── 基类类型 ──
    enum class BaseClass { Body, Rocket };
    BaseClass baseClass = BaseClass::Rocket;

    float structureMass_kg   = 0.f;
    float maxAngularVel_dps  = 240.f;
    float angularAccel_dps2  = 360.f;   // 名义角加速度上限(仅作 clamp)；真能拿到的是 可用力矩/I
    // 动量轮扭矩上限 (N·m)。0 → 用调用方给的阵营默认（ShipPlayer 1e8 / ShipEnemy 5e6）。
    float reactionWheelTorque_Nm = 0.f;

    bool isReflective = false;

    std::vector<HullLayerDef> layers;

    // 船体填充使用的外层（cfg.layers 下标）；-1 = 自动（按 y 跨度启发式）
    int outerLayer = -1;

    // 船体填充轮廓（编辑器节点组；空 = 从外层甲片派生/自动）。
    // 与物理甲片无关，模块裁剪不会在填充上挖洞。
    HullOutline hullOutline;

    std::vector<ShipModule> modules;

    CombatDef combat;

    ControlDef control;

    bool  hasCrew = false;
    float crewHP  = 100.f;

    bool  canTrackTarget = false;
    float radarRange_m   = 0.f;
    bool  hasECM   = false;
    bool  hasDecoy = false;

    bool canRepair = false;

    bool forceNoRadar = false;
    bool forceNoECM   = false;
};

// ════════════════════════════════════════════════════════════
// 装甲质量（几何）：单片甲片质量
// ════════════════════════════════════════════════════════════
// ★ 全项目唯一实现：运行时结构质量/惯量（ShipMassModel::build）与编辑器每层重量标签
//   （ArmorEditor::updateWeightLabels 按 layerId 求和）共用同一口径。
// ════════════════════════════════════════════════════════════
// 单片甲片质量 (kg) = (平均圆半径 × 片长) × 厚度 × 密度。
//   船体沿纵轴对称 ⇒ 甲片的"第三维"取两端 |x| 的平均（= 该片到船轴的平均半径）；
//   左右镜像两片之和 = 全宽 × 片长（等宽段上恰等于 w×L）。
//   片长用 ArmorPlate::length（InitPlate 已算），与端点顺序无关。
//   material 为空/密度非正 → 回退钢 (7800 kg/m³)。
inline float ArmorPlateMassKg(const ArmorPlate& p) {
    const float rho   = (p.material && p.material->density > 0.f) ? p.material->density : 7800.f;
    const float meanR = (std::abs(p.localA.x) + std::abs(p.localB.x)) * 0.5f;
    return meanR * p.length * p.originalThickness_m * rho;
}
