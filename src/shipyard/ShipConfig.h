#pragma once
#include "../system/armor/Material.h"      // Material, Materials
#include "../system/armor/ArmorPlate.h"    // ModuleSpec, HullSection, ModuleShape, ModuleType
#include "../system/weapon/AmmoType.h"     // AmmoType, AmmoSlot
#include "../system/weapon/MissileAmmoType.h" // GuidanceMode, FuzeMode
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
    Launcher,    // 发射管     → 生成 MissileLauncher（引用弹药架）
    Magazine,    // 弹药架     → 生成 MissileMagazine（弹药 + 战斗部）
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
    float muzzleDist_m = 0.f;
    std::vector<AmmoSlot> slots;   // 弹种 + 容量
};

// ── 发射管 ──
struct LauncherDef {
    enum class Mission { AntiShip, Interceptor };
    Mission mission = Mission::AntiShip;
    float cooldown_s = 0.5f;
    bool  canBeamRiding = false;    // 支持驾束核弹（V 键意图）
    const char* magazineModuleId = nullptr;  // ★ 指向本舰 Magazine 模块 id

    struct LaunchProfile {          // 发射预设（替代 executeCommand/setBaseCmd 硬编码）
        GuidanceMode guidance        = GuidanceMode::ImprovedPN;
        float        navGain         = 5.f;
        FuzeMode     fuze            = FuzeMode::Proximity;
        float        proxDist        = 200.f;
        float        contactStandoff = 10.f;
        bool         isInterceptor   = false;
    };
    LaunchProfile profile;
};

// ── 弹药架 ──
struct MissileAmmoDef;   // 前置声明（本文件下方定义）

// ── 近防炮台 ──
struct CiwsDef {
    float cooldown_s    = 0.03f;
    float closingTime_s = 4.f;
    float muzzleDist_m  = 25.f;
    AmmoType ammo;
    int capacity = 0;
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

    // Chemical（Rocket::Config 消费）
    float maxThrust_N         = 0.f;
    float exhaustVelocity_mps = 0.f;
    float propellantMass_kg   = 0.f;
};

// ── 战斗部定义（配置层参数；装配时实例化为 Warhead 对象）──
struct WarheadDef {
    enum class Kind { Kinetic, Nuclear };
    Kind kind = Kind::Kinetic;

    // Kinetic（→ KineticWarhead: 材料+半径+长度 → 质量推导）
    const Material* material = &Materials::STEEL;
    float radius_m = 0.10f;
    float length_m = 0.02f;

    // Nuclear（→ NuclearWarhead: 能量 + 等离子体质量）
    float yield_J      = 4.184e13f;   // 10 kt TNT
    float plasmaMass_kg = 100.f;
};

// ── 配置侧弹种（= MissileAmmoType 字段 + 内嵌战斗部定义）──
struct MissileAmmoDef {
    const char* name = "HVAR";

    // 弹体
    float dryMass_kg        = 100.f;
    float propellantMass_kg = 200.f;
    float thrust_N          = 150000.f;
    float exhaustVelocity_mps = 5000.f;

    // 战斗部（内嵌定义 → 装配器实例化）
    WarheadDef warhead;

    // 默认发射指令（LauncherDef.profile 可覆盖）
    GuidanceMode defaultGuidance = GuidanceMode::ImprovedPN;
    float        defaultNavGain  = 5.f;
    FuzeMode     defaultFuze     = FuzeMode::Proximity;
    float        defaultProxDist = 200.f;
    float        defaultStandoff = 10.f;

    // 弹体装甲
    const Material* bodyScheme    = &Materials::ALUMINUM;
    float           bodyThickness = 0.005f;
    float           bodyLength    = 2.0f;
    float           bodyWidth     = 0.2f;

    // 弹药库
    int        ammoPerShot = 1;
    sf::Color  color       = sf::Color::Yellow;
};

struct MagazineDef {
    MissileAmmoDef ammo;
    int capacity = 0;
};

// ── 火控 / 交战规则 ──
struct CombatDef {
    float phi              = 0.2f;   // 威胁判定角度 (rad)
    float ciwsMaxTime      = 4.f;    // CIWS 最大迎击时间 (s)

    int   asmSalvoCount    = 4;      // 对舰导弹批次发数

    int   maxBatchesPerShip  = 1;    // 单舰对单目标最大批次数
    int   maxBatchesGlobal   = 2;    // 全阵营对单目标最大批次数
    int   batchSize          = 2;    // 每批次拦截弹发数

    struct NukeProfile {             // 驾束核弹发射预设
        float proxDist        = 300.f;
        float contactStandoff = 10.f;
        float navGain         = 1.f;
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
    const char* id   = nullptr;    // ★ 稳定标识：仅用于 config 内交叉引用，装配时一次解析
    ModuleSpec  geom;              // 几何 + 显示名 + ModuleType（死亡语义，原样）

    bool canCookoff = false;

    ModuleRole role = ModuleRole::Hull;
    GunDef       gun;       // role==Gun
    LauncherDef  launcher;  // role==Launcher
    MagazineDef  magazine;  // role==Magazine
    CiwsDef      ciws;      // role==Ciws
    TankDef      tank;      // role==Tank
    EngineDef    engine;    // role==Engine

    // ── 静态工厂（数据表达辅助，非游戏逻辑）──
    static ShipModule Hull(const char* id, ModuleSpec geom) {
        ShipModule m; m.id = id; m.geom = geom; m.role = ModuleRole::Hull; return m;
    }
    static ShipModule Gun(const char* id, ModuleSpec geom, const GunDef& g) {
        ShipModule m; m.id = id; m.geom = geom; m.role = ModuleRole::Gun; m.gun = g; return m;
    }
    static ShipModule Launcher(const char* id, ModuleSpec geom, const LauncherDef& l) {
        ShipModule m; m.id = id; m.geom = geom; m.role = ModuleRole::Launcher; m.launcher = l; return m;
    }
    static ShipModule Magazine(const char* id, ModuleSpec geom, const MagazineDef& mag) {
        ShipModule m; m.id = id; m.geom = geom; m.role = ModuleRole::Magazine; m.magazine = mag; return m;
    }
    static ShipModule Ciws(const char* id, ModuleSpec geom, const CiwsDef& c) {
        ShipModule m; m.id = id; m.geom = geom; m.role = ModuleRole::Ciws; m.ciws = c; return m;
    }
    static ShipModule Tank(const char* id, ModuleSpec geom, const TankDef& t) {
        ShipModule m; m.id = id; m.geom = geom; m.role = ModuleRole::Tank; m.tank = t; return m;
    }
    static ShipModule Engine(const char* id, ModuleSpec geom, const EngineDef& e) {
        ShipModule m; m.id = id; m.geom = geom; m.role = ModuleRole::Engine; m.engine = e; return m;
    }
    static ShipModule Nozzle(const char* id, ModuleSpec geom) {
        ShipModule m; m.id = id; m.geom = geom; m.role = ModuleRole::Nozzle; return m;
    }
};

// ════════════════════════════════════════════════════════════
// 船壳层（纯几何，无角色）
// ════════════════════════════════════════════════════════════
struct HullLayerDef {
    const char* name;
    const Material* material;
    float thickness_m;
    bool isReflective = false;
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
    float dryMass_kg         = 80.f;
    float maxAngularVel_dps  = 240.f;
    float angularAccel_dps2  = 360.f;

    // ── 尺寸 (用于转动惯量推算) ──
    float colliderW = 50.f;
    float colliderH = 100.f;

    // ── 甲块宽度（Player 0.01m, Enemy 0.1m）──
    float blockWidth_m = 0.1f;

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
