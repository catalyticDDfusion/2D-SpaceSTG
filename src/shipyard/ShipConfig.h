#pragma once
#include "../system/armor/Material.h"      // Material, Materials
#include "../system/armor/ArmorPlate.h"    // ModuleSpec, HullSection, ModuleShape, ModuleType
#include "../system/weapon/AmmoType.h"     // AmmoType, AmmoSlot
#include "../system/weapon/MissileAmmoType.h" // FuzeMode
#include "../system/fluid/Tank.h"          // FluidType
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
    float     capacity_kg    = 0.f;
    int       priority       = 0;       // 0=优先消耗, 1=常规, 2=应急
    float     reserveFraction = 0.1f;   // 应急保留 = capacity × reserveFraction
};

// ── 引擎 / 反应堆（★ 可摧毁：绑定该模块健康）──
struct EngineDef {
    enum class Type { None, Fusion, Chemical };
    Type type = Type::None;

    // Fusion（PropulsionSystem::init 消费）
    float reactorVolume_m3  = 0.f;
    float expansionRatio    = 0.f;

    // Chemical（推进剂由储罐提供，不在此声明）
    float maxThrust_N         = 0.f;
    float exhaustVelocity_mps = 0.f;
};

// 反应堆容积 (m³) = 以模块半宽(正方形半边长)为半径的球体积 —— 硬件推导
// ShipHardware::Build 装配时覆盖 reactorVolume_m3，取代预制数值。
inline float ReactorVolumeM3(float halfWidth) {
    const float PI = 3.14159265f;
    const float r  = halfWidth;
    return (4.f/3.f)*PI*r*r*r;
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

    // 弹架槽：引用一个全局弹种 id，装 count 枚；导引率/引信随槽可调（下单时快照进 LaunchCommand）
    struct Slot {
        const char*     missileId = nullptr;  // 引用的全局导弹 id（驻留舰船池）
        MissileAmmoType ammo;                 // 注册表解析拷贝（含 id/warheadDef；warhead 运行时注入）
        int             count = 0;            // 装几枚
        float           navGain = 2.f;        // ★ 导引率（发射时填入 LaunchCommand；随槽动态可调）
        FuzeMode        fuze = FuzeMode::Proximity;   // ★ 引信模式（近炸/碰炸）
        float           proxDist = 200.f;             // ★ 近炸炸高（仅 fuze==Proximity 生效）
        float           contactStandoff = 10.f;       // ★ 碰炸炸距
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

    struct NukeProfile {             // 驾束核弹发射预设
        float proxDist        = 300.f;
        float contactStandoff = 10.f;
        float navGain         = 2.f;
    } nuke;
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

    // ── 静态工厂（数据表达辅助，非游戏逻辑）──
    static ShipModule Hull(ModuleSpec geom) {
        ShipModule m; m.geom = geom; m.role = ModuleRole::Hull; return m;
    }
    static ShipModule Gun(ModuleSpec geom, const GunDef& g) {
        ShipModule m; m.geom = geom; m.role = ModuleRole::Gun; m.gun = g; return m;
    }
    static ShipModule Launcher(ModuleSpec geom, const LauncherDef& l) {
        ShipModule m; m.geom = geom; m.role = ModuleRole::Launcher; m.launcher = l; return m;
    }
    static ShipModule Magazine(ModuleSpec geom, const MagazineDef& mag) {
        ShipModule m; m.geom = geom; m.role = ModuleRole::Magazine; m.magazine = mag; return m;
    }
    static ShipModule Ciws(ModuleSpec geom, const CiwsDef& c) {
        ShipModule m; m.geom = geom; m.role = ModuleRole::Ciws; m.ciws = c; return m;
    }
    static ShipModule Tank(ModuleSpec geom, const TankDef& t) {
        ShipModule m; m.geom = geom; m.role = ModuleRole::Tank; m.tank = t; return m;
    }
    static ShipModule Engine(ModuleSpec geom, const EngineDef& e) {
        ShipModule m; m.geom = geom; m.role = ModuleRole::Engine; m.engine = e; return m;
    }
    static ShipModule Nozzle(ModuleSpec geom) {
        ShipModule m; m.geom = geom; m.role = ModuleRole::Nozzle; return m;
    }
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
    // 质量/质心/转动惯量由 ShipMassModel 推导（装甲+结构+燃料），"干质量"概念已退役。
    // 本字段只存"未建模的结构残余"(手填, 当前 0)，作为质量模型的加性旋钮。
    float structureMass_kg   = 0.f;
    float maxAngularVel_dps  = 240.f;
    float angularAccel_dps2  = 360.f;
    // 魔法动量轮扭矩上限 (N·m)。0 → 由 angularAccel_dps2 × I_full 自动推导，
    // 使满载舰恰好达到 maxAngAccel（保持手感）；I 越大 → 实际角加速度越小 → 真变慢。
    float reactionWheelTorque_Nm = 0.f;

    // ── 尺寸 (用于转动惯量推算) ──
    float colliderW = 50.f;
    float colliderH = 100.f;

    // ── 甲块宽度（Player 0.01m, Enemy 0.1m）──
    float blockWidth_m = 0.1f;

    // ── 船壳段长（Player 1m, Enemy 10m）：段按此向上取整切片成多边形边数 ──
    float armorSegmentLen_m = 10.f;

    // ── 反射层开关（整船：REF_on/REF_off；对所有船壳层生效 → 装甲热辐射免疫）──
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
// 干质量推导: 干质量 = 模块 + 装甲 + 结构
// ════════════════════════════════════════════════════════════
// 装甲质量推导: 单层装甲质量 (kg) = Σ(段面面积×厚度×层材料密度)  [几何推导]
// 全舰质量/质心/转动惯量由 ShipMassModel 统一推导（含装甲段位置），此处仅按层算总质量
// 供编辑器显示；ShipDryMassKg("干质量") 概念已退役。
// ════════════════════════════════════════════════════════════
// 单层装甲质量 (kg)：Σ(段面面积×厚度×层材料密度)  [几何推导]
inline float ArmorLayerMassKg(const HullLayerDef& l) {
    const float rho = (l.material && l.material->density > 0.f)
                          ? l.material->density : 7800.f;
    float m = 0.f;
    for (const auto& s : l.hullSections) {
        const float area = (s.wStart + s.wEnd) * 0.5f * (s.yEnd - s.yStart);  // 梯形面面积 (w=全宽)
        m += area * l.thickness_m * rho;
    }
    return m;
}
