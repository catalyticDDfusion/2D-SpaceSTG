#pragma once
#include <SFML/System/Vector2.hpp>
#include <string>
#include <vector>
#include "EngageMode.h"   // EngageMode / WeaponGroup（武器组三态按钮的真源）

// ============================================================
// TelemetrySnapshot — 遥测快照（sim → 上层的只读契约）
// ============================================================
//   本结构不含任何 sim 类型（只有 POD + sf::Vector2f），这是它既能被各方共用
//   又不把 sim 与 ui 拖成环形依赖的原因 —— 加字段时请守住这条。
// ============================================================

struct TelemetrySnapshot {
    float propellant_kg    = 0.f;   // H2O / 单一推进剂当前量
    float maxPropellant_kg = 0.f;
    float fusionFuel_kg    = 0.f;   // 氘 / 聚变燃料当前量
    float maxFusionFuel_kg = 0.f;

    float throttle       = 0.f;     // 0..1 (或 >1 表示过载)
    float afterburner    = 0.f;     // 0..1 水喷射比例
    float thrust_N       = 0.f;
    float exhaustVel_mps = 0.f;     // Ve
    float massFlow_kgs   = 0.f;     // 总质量流率

    float accel_gees = 0.f;
    float speed_mps  = 0.f;
    float totalMass_kg = 0.f;      // 船总质量 = 结构 + 全部存活罐（Δv 计算用）
    sf::Vector2f position;
    sf::Vector2f velocity;
    // ★ 导航用姿态/能力（EnemyCmd 制导/仲裁需要）+ 小地图圆缘角度盘
    float angle            = 0.f;   // 船头角度 (deg, 0 = +x，顺时针)
    float angularVelocity  = 0.f;   // 角速度 (deg/s)
    float maxAccel_mps2    = 0.f;   // 满油门线加速度 (m/s²)
    // 以当前角速度全力反转，还会【多转】多少度才停住（恒 ≥ 0，deg）。
    float brakeDist_deg    = 0.f;

    const char* reactorMode     = "OFF";
    float reactorTemp_keV       = 0.f;
    float reactorPressure_MPa   = 0.f;
    float fusionPower_MW        = 0.f;
    // 分反应聚变功率 (W) —— 存基单位 W，直接喂 numFormat(v, "W", Prefix)
    float fusionPowerDD_W       = 0.f;
    float fusionPowerDT_W       = 0.f;
    float fusionPowerDHe3_W     = 0.f;
    float waterFlow_kgs         = 0.f;   // 水 / 加力工质流率
    float deutFlow_kgs          = 0.f;   // 氘流率
    bool  overloading           = false;

    int missileCount = 0;                 // 全弹架导弹总数
    float bulletSpeed_mps = 0.f;
    // 导弹发射能力：发射管【任一存活】即可发（多管互为备份）⇒ 全毁才为 false。
    //   UI 据此把"反舰弹 / 拦截弹"栏位的备弹条标红。无发射管 → true（与"没装导弹"区分）。
    bool  missileLaunchCapable = true;

    // ── 炮塔弹药（多炮塔兼容：每门主炮/近防炮一门，含每槽弹量 + 炮塔存活）──
    struct SlotStatus {
        float ammo     = 0.f;   // 当前槽弹量
        float capacity = 0.f;   // 槽容量（算填充比）
        const char* name = "";  // 弹种名（AmmoType::name，如 "AP"/"Nuke"）——切换显示用
    };
    struct TurretStatus {
        bool  alive = false;              // 炮塔存活（含模块摧毁判定）
        int   currentSlot = 0;            // 当前选中槽（弹种切换的显示真源）
        std::vector<SlotStatus> slots;    // 每槽弹药（主炮可多槽；CIWS 单槽）
    };
    std::vector<TurretStatus> mainGuns;   // 每门主炮
    std::vector<TurretStatus> ciwsGuns;   // 每门近防炮

    // ── 导弹弹型（多槽混装：每槽一弹型，含余量 + 容量 + 类型标签）──
    struct MissileTypeStatus {
        const char* id       = "";        // 弹型 id（如 "hv_ar"）
        const char* name     = "";        // 弹型名（如 "HVAR"）
        int         count    = 0;         // 该弹型当前余量
        int         capacity = 0;         // 该弹型装填量
        bool        asmCandidate = false; // 声明了对舰任务（反舰弹组只列候选）
        bool        interceptorCandidate = false; // 声明了拦截任务（拦截弹组只列候选）
        bool        asmSelected = false;         // 反舰组大条落在这一槽
        bool        interceptorSelected = false; // 拦截组大条落在这一槽
    };
    std::vector<MissileTypeStatus> missiles;   // 每弹型一槽

    // ── 弹药池（HUD 的池行）：垂发 = VLS 坑位，水平 = 弹药架；都按弹种聚合 ──
    //   capacity 含被毁部分；rounds + destroyed ≤ capacity。queued = 待发架该弹种条数。
    //   ★ 角色/选中态与 MissileTypeStatus 同一判据：HUD 据此决定该行能否点、点哪个任务，
    //     不必再回头翻 MissileTypeStatus。
    struct MissilePoolStatus {
        const char* id      = "";   // 弹种 id（选弹命令的载荷）
        const char* name    = "";   // 弹种名（HUD 标签）
        int rounds    = 0;          // 可用余量
        int capacity  = 0;          // 满装量（含被毁）
        int destroyed = 0;          // 被毁模块上的容量（红块）
        int queued    = 0;          // 待发架里该弹种的条数（仅水平发射管有别）
        bool asmCandidate         = false; // 声明了对舰任务 ⇒ 可点名到反舰组
        bool interceptorCandidate = false; // 声明了拦截任务 ⇒ 可点名到拦截组
        bool asmSelected          = false; // 反舰组当前点名这一弹种
        bool interceptorSelected  = false; // 拦截组当前点名这一弹种
    };
    std::vector<MissilePoolStatus> vlsPools;         // 垂发
    std::vector<MissilePoolStatus> horizontalPools;  // 水平

    // ── 模块实例（通用表；武器只引用 moduleId）──
    struct ModuleStatus {
        int         id       = -1;   // armor moduleId
        int         pairId   = -1;   // 对称对共享；非对称 = 自己
        bool        mirrored = false;
        const char* name     = "";   // 指向 ModuleDef::name，生命周期同 ArmorSystem
    };
    std::vector<ModuleStatus> modules;

    // ── 倾斜发射器分组（HUD 的组尾开关：一组 = 一个左右对称对 pairId）──
    struct RailGroupStatus {
        int         id      = -1;    // 组下标（SetRailGroupEnabled 的载荷）
        int         pairId  = -1;
        const char* name    = "";    // 组标签（模块名）
        bool        enabled = true;  // OFF = 本组不再接火控订单
    };
    std::vector<RailGroupStatus> railGroups;

    // ── 倾斜发射器（只给 HUD 弹药展示用；当前只消费第一组）──
    struct RailAmmoStatus {
        int  moduleId    = -1;  // 查 modules[moduleId]
        int  groupId     = -1;  // 查 railGroups[groupId]
        int  rounds      = 0;   // 当前格数
        int  capacity    = 0;   // 总格数
        int  reloads     = 0;   // 剩余重装次数
        int  reloadsMax  = 0;   // 初始重装次数（底部分段条总段数）
        bool  alive      = false;
        bool  reloading  = false;
        float reloadProgress = 0.f;   // 0..1，换弹滑动条
    };
    std::vector<RailAmmoStatus> railLaunchers;

    EngageMode weaponMode[kWeaponGroupCount] = {
        EngageMode::Auto, EngageMode::Auto, EngageMode::Auto, EngageMode::Auto };

    float crewHP    = 100.f;
    float maxCrewHP = 100.f;

    // ── 命令执行反馈 ──
    struct Feedback {
        std::string actionId;   // "MISSILE", "REACTOR", "GUN", "RADAR"
        std::string result;     // "LAUNCHED", "NO_AMMO", "NO_TARGET", "INVALID_SEQ"
    };
    std::vector<Feedback> lastFeedbacks;

    // ── 关卡状态 ──
    // ★ 由 PlayingState 填（不是舰船遥测，与 lastFeedbacks 同属"事后补写"的字段）。
    int aliveEnemies = 0;   // 存活敌舰数（残骸不计）；关卡结束判定用
    // ★ 只表示"本帧锁着"这一个状态量，不表示"曾经锁过" —— 要不要锁存由
    //   LevelDirector 按轨道决定（教学步骤锁存 / 结束判定每帧重算），与 lastFeedbacks 同理。
    bool hasLockTarget = false;

    // 玩家主炮自瞄开关（纯输入/UI 状态，由 PlayingState 填；准心快捷读数显示 ON/OFF）。
    bool autoAim = false;

    bool fuelLow    = false;
    bool fusionLow  = false;

    const char* radarMode = "OFF";
    float thermalTemp_C   = 35.f;
    bool  thermalWarning  = false;
    bool  ecmActive       = false;
};
