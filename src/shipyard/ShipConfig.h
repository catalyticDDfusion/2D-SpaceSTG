#pragma once
#include "../contract/Material.h"      // Material, Materials
#include "core/Constants.h"                 // Const::PI
#include "../contract/ArmorPlate.h"    // ModuleSpec, HullSection, ModuleShape, ModuleType
#include "../contract/AmmoType.h"     // AmmoType, AmmoSlot
#include "../contract/MissileAmmoType.h" // FuzeMode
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
};

// ════════════════════════════════════════════════════════════
// 子系统载荷定义
// ════════════════════════════════════════════════════════════

// ── 炮 ──
struct GunDef {
    float cooldown_s   = 0.5f;

    // ── 炮塔/炮管参数 ──
    // 射界零点 = 炮台安装朝向（模块 rotation_deg），rotation=0 → 以船头为基准。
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

    // ── 炮塔/炮管参数（同主炮 GunDef）──
    // 射界零点 = 炮台安装朝向（模块 rotation_deg）
    float rotSpeed_dps        = 0.f;  // 旋转速度 (度/秒); 0 = 固定炮
    float barrelLength_m      = 0.f;  // 炮管长度 (m)
    float barrelRadius_m      = 0.f;  // 炮管半径/半宽 (m)
    float firingArcStart_deg  = 0.f;  // 射界起点 (相对炮台朝向, 度)
    float firingArcEnd_deg    = 0.f;  // 射界终点 (相对炮台朝向, 度)
};

// ── 流体储罐 ──
struct TankDef {
    FluidType fluid          = FluidType::Deut;
    // ★ 派生量：capacity = TankCapacityKg(hw, hh, fluid)，由 ShipHardware::Build / 编辑器回写。
    //   不参与文件读写（txt 里的 capacity 键已废弃）—— 避免"能填但不生效"。
    float     capacity_kg    = 0.f;
    int       priority       = 0;       // 0=优先消耗, 1=常规, 2=应急
    float     reserveFraction = 0.1f;   // 应急保留 = capacity × reserveFraction
};

// ── 引擎 / 反应堆（★ 可摧毁：绑定该模块健康）──
struct EngineDef {
    enum class Type { None, Fusion, Chemical };
    Type type = Type::None;

    // Fusion（PropulsionSystem::init 消费）
    // ★ 派生量：reactorVolume_m3 = ReactorVolumeM3(hw)，由 ShipHardware::Build / 编辑器回写。
    //   不参与文件读写（txt 里的 reactorVolume 键已废弃）—— 避免"能填但不生效"。
    float reactorVolume_m3  = 0.f;
    float expansionRatio    = 0.f;

    // Chemical（推进剂由储罐提供，不在此声明）
    float maxThrust_N         = 0.f;
    float exhaustVelocity_mps = 0.f;
};

// 反应堆容积 (m³) = 以模块半宽(正方形半边长)为半径的球体积（唯一推导式；配置里没有该键）
inline float ReactorVolumeM3(float halfWidth) {
    const float r  = halfWidth;
    return (4.f/3.f)*Const::PI*r*r*r;
}

// ── 弹药架（多槽混装：每槽 = 弹种引用 + 数量；任务归属）──
// 弹种定义独立在 data/missiles/*.txt（全局 id），弹架只"选哪种弹 + 装几枚"。
struct MagazineDef {
    enum class Mission { AntiShip, Interceptor };
    Mission mission      = Mission::AntiShip;  // 弹架任务（发射请求按任务找弹架）
    bool    canBeamRiding = false;             // 弹架支持驾束核弹（V 键意图）

    // ── 候选弹种（模块定义的固有属性）──
    // 挂载时实例只能从这份清单里选弹种（编辑器下拉的数据源，杜绝手打 id 出错）。
    // 指针驻留模块定义文档 / 注册表池（进程级存活）。
    std::vector<const char*> candidates;

    // 弹架槽：引用一个全局弹种 id，装 count 枚
    // ★ 导引率/引信/近炸距离不随槽 —— 唯一来源是 ShipCommand::MissileTuning（cmd 层）。
    struct Slot {
        const char*     missileId = nullptr;  // 引用的全局导弹 id（驻留舰船池）
        MissileAmmoType ammo;                 // 注册表解析拷贝（含 id/warheadDef；warhead 由 Missile 构造时自造）
        int             count = 0;            // 装几枚
    };
    std::vector<Slot> slots;
};

// ── 火控 / 交战规则 ──
struct CombatDef {
    float phi              = 0.2f;   // 威胁判定角度 (rad)
    float ciwsMaxTime      = 4.f;    // CIWS 最大迎击时间 (s)
    float interceptorMinRange_m = 800.f;   // 拦截弹近界 (m)：来袭弹近于此距离不再发射（只挡新建批次，已入队订单照发）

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

    ModuleRole role = ModuleRole::Hull;
    GunDef       gun;       // role==Gun
    LauncherDef  launcher;  // role==Launcher
    MagazineDef  magazine;  // role==Magazine
    CiwsDef      ciws;      // role==Ciws
    TankDef      tank;      // role==Tank
    EngineDef    engine;    // role==Engine
};

// ════════════════════════════════════════════════════════════
// 船壳层（纯几何，无角色）
// ════════════════════════════════════════════════════════════
struct HullLayerDef {
    const Material* material;
    float thickness_m;
    std::vector<HullSection> hullSections;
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

    // ── 运动参数 ──
    // 质量/质心/转动惯量 = ShipMassModel（装甲+结构残余）+ 存活燃料聚合；"干质量"已退役。
    // 本字段只存"未建模的结构残余"(手填, 当前 0)，作为质量模型的加性旋钮。
    float structureMass_kg   = 0.f;
    float maxAngularVel_dps  = 240.f;
    float angularAccel_dps2  = 360.f;
    // 魔法动量轮扭矩上限 (N·m)。0 → 由 angularAccel_dps2 × I_full 自动推导，
    // 使满载舰恰好达到 maxAngAccel（保持手感）；I 越大 → 实际角加速度越小 → 真变慢。
    float reactionWheelTorque_Nm = 0.f;

    // ── 甲块宽度（Player 0.01m, Enemy 0.1m）──
    float blockWidth_m = 0.1f;

    // ── 船壳段长（Player 1m, Enemy 10m）：段按此向上取整切片成多边形边数 ──
    float armorSegmentLen_m = 10.f;

    // ── 反射层开关（整船：REF_on/REF_off；对所有船壳层生效 → 装甲热辐射 99% 减免）──
    bool isReflective = false;

    // ── 船壳层（纯几何）──
    std::vector<HullLayerDef> layers;

    // ── 设备模块（几何 + 角色 + 载荷，唯一事实源）──
    std::vector<ShipModule> modules;

    // ── 火控 / 交战规则 ──
    CombatDef combat;

    // ── 操控手感 ──
    ControlDef control;

    // ── 乘员 ──
    bool  hasCrew = false;
    float crewHP  = 100.f;

    // ── 传感器 / 电子战（未来）──
    bool  canTrackTarget = false;
    float radarRange_m   = 0.f;
    bool  hasECM   = false;
    bool  hasDecoy = false;

    // ── 特殊 ──
    bool canRepair = false;

    // ── 能力标签（覆盖自动推导）──
    bool forceNoRadar = false;
    bool forceNoECM   = false;
};

// ════════════════════════════════════════════════════════════
// 装甲质量（几何）：单段质量 = 梯形面积 × 厚度 × 层材料密度
// ════════════════════════════════════════════════════════════
// ★ 唯一实现：ShipMassModel::build 与 ArmorLayerMassKg（编辑器按层显示）共用。
// ════════════════════════════════════════════════════════════
// 单个装甲段的质量 (kg)；material 为空/密度非正 → 回退钢 (7800 kg/m³)
inline float ArmorSectionMassKg(const HullSection& s, const Material* mat, float thickness_m) {
    const float rho  = (mat && mat->density > 0.f) ? mat->density : 7800.f;
    const float area = (s.wStart + s.wEnd) * 0.5f * (s.yEnd - s.yStart);  // 梯形面面积 (w=全宽)
    return area * thickness_m * rho;
}

// 单层装甲质量 (kg) = Σ 段质量 —— 仅供编辑器按层显示
inline float ArmorLayerMassKg(const HullLayerDef& l) {
    float m = 0.f;
    for (const auto& s : l.hullSections)
        m += ArmorSectionMassKg(s, l.material, l.thickness_m);
    return m;
}
