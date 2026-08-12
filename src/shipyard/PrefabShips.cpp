#include "PrefabShips.h"

namespace {

// ════════════════════════════════════════════════════════════
// 弹种种子（每个弹药架模块持有自己的值副本 → 单船可编辑）
// ════════════════════════════════════════════════════════════

// 反舰导弹: 核战斗部 10kt
const MissileAmmoDef HVAR_SEED = {
    "HVAR",                                   // name
    100.f, 200.f, 150000.f, 5000.f,           // 弹体
    { WarheadDef::Kind::Nuclear,
      &Materials::STEEL, 0.10f, 0.0204f,
      4.184e13f, 100.f },                     // 战斗部 (核)
    GuidanceMode::ImprovedPN, 5.f,
    FuzeMode::Proximity, 200.f, 10.f,         // 默认发射指令
    &Materials::ALUMINUM, 0.005f, 2.0f, 0.2f,
    1, sf::Color::Yellow                      // 弹体装甲/弹药库
};

// 动能拦截弹: 钢质杆状战斗部
const MissileAmmoDef KINETIC_INT_SEED = {
    "KINETIC_INT",                            // name
    100.f, 200.f, 150000.f, 6000.f,           // 弹体
    { WarheadDef::Kind::Kinetic,
      &Materials::STEEL, 0.10f, 0.0204f,
      0.f, 0.f },                             // 战斗部 (动能)
    GuidanceMode::ImprovedPN, 5.f,
    FuzeMode::Contact, 50.f, 5.f,             // 默认发射指令
    &Materials::ALUMINUM, 0.003f, 2.0f, 0.2f,
    1, sf::Color::Cyan                        // 弹体装甲/弹药库
};

// CIWS 弹种
const AmmoType CIWS_AMMO = {
    "CIWS", &Materials::STEEL, 0.01f, 0.204f,
    2000.f, sf::Color::Yellow, 1, 4.f
};

// ── 常用材料宏 ──
const Material* S = &Materials::STEEL;
const Material* T = &Materials::TITANIUM;
const Material* A = &Materials::ALUMINUM;

}  // namespace

namespace PrefabShips {

// ============================================================
// PlayerStandard
// ============================================================

ShipConfig PlayerStandard() {
    ShipConfig cfg;
    cfg.name            = "Standard Cruiser";
    cfg.prefabId        = "player_standard";
    cfg.baseClass       = ShipConfig::BaseClass::Body;
    cfg.dryMass_kg      = 1500000.f;
    cfg.maxAngularVel_dps = 240.f;
    cfg.angularAccel_dps2 = 360.f;
    cfg.blockWidth_m    = 0.01f;   // ★ Player: 精细甲块
    cfg.colliderW       = 50.f;
    cfg.colliderH       = 100.f;

    // ── 乘员 ──
    cfg.hasCrew = true;
    cfg.crewHP  = 100.f;

    // ── 船壳层 ──
    cfg.layers = {
        { "惠盾", S, 0.02f, true, {
            {  -190,  -148,    0,   36,   5 },
            {  -148,   -53,   36,   54,   6 },
            {   -53,    64,   54,   54,   9 },
            {    64,    94,   54,   72,   5 },
            {    94,   145,   72,   72,   4 },
            {   145,   185,   72,   48,   2 },
        }},
        { "主装甲", S, 0.1f, true, {
            {  -180,  -140,    0,   30,   5 },
            {  -140,   -50,   30,   45,   6 },
            {   -50,    60,   45,   45,   9 },
            {    60,    90,   45,   60,   5 },
            {    90,   140,   60,   60,   4 },
            {   140,   180,   60,   40,   2 },
        }},
    };

    // ── 设备模块（几何 + 角色 + 载荷）──
    cfg.modules = {
        // 主炮
        ShipModule::Gun("main_gun",
            { "MainGun", ModuleShape::Rect, 0, -125, 10, 15, 0, S, 0.06f,
              sf::Color(255,160,40), ModuleType::Attack },
            { 0.05f, 0.f, {
                { {"AP", S, 0.04f, 0.0255f, 20000.f, sf::Color{255,240,100}}, 10000 }
            }}),

        // 近防炮台 ×2
        ShipModule::Ciws("ciws_l",
            { "CIWS_L", ModuleShape::Rect, -18, 95, 8, 8, 0, A, 0.02f,
              sf::Color(100,255,100), ModuleType::Attack },
            { 0.01f, 4.f, 25.f, CIWS_AMMO, 5000 }),
        ShipModule::Ciws("ciws_r",
            { "CIWS_R", ModuleShape::Rect, 18, 95, 8, 8, 0, A, 0.02f,
              sf::Color(100,255,100), ModuleType::Attack },
            { 0.01f, 4.f, 25.f, CIWS_AMMO, 5000 }),

        // 乘员舱
        ShipModule::Hull("crew",
            { "Crew", ModuleShape::Rect, 0, -85, 12, 20, 0, T, 0.08f,
              sf::Color(80,180,255), ModuleType::Crew }),

        // 储罐 ×2
        ShipModule::Tank("deut_tank",
            { "DeutTank", ModuleShape::Rect, 0, 70, 10, 10, 0, S, 0.005f,
              sf::Color(80,220,220), ModuleType::PowerStorage },
            { FluidType::Deut, 50000.f, 0, 0.1f }),
        ShipModule::Tank("h2o_tank",
            { "H2OTank", ModuleShape::Rect, 0, -20, 15, 40, 0, A, 0.003f,
              sf::Color(200,200,220), ModuleType::Propulsion },
            { FluidType::H2O, 450000.f, 0, 0.1f }),

        // 聚变引擎 / 反应堆
        ShipModule::Engine("reactor",
            { "Reactor", ModuleShape::Rect, 0, 130, 22, 22, 0, T, 0.1f,
              sf::Color(200,100,200), ModuleType::PowerGen },
            { EngineDef::Type::Fusion, 1000.f, 50.f, 0.f, 0.f, 0.f }),

        // 尾焰锚点
        ShipModule::Nozzle("nozzle",
            { "Nozzle", ModuleShape::Trap, 0, 170, 6, 12, 12, S, 0.03f,
              sf::Color(160,160,160), ModuleType::Propulsion }),

        // ── 导弹发射管 + 弹药架（★ 几何为占位，位置待用户修正）──
        ShipModule::Launcher("launcher_asm",
            { "Launcher_ASM", ModuleShape::Rect, 0, -45, 10, 14, 0, S, 0.05f,
              sf::Color(255,200,120), ModuleType::Attack },
            { LauncherDef::Mission::AntiShip, 0.05f, true, "mag_asm",
              { GuidanceMode::ImprovedPN, 5.f, FuzeMode::Proximity, 200.f, 10.f, false } }),
        ShipModule::Magazine("mag_asm",
            { "Mag_ASM", ModuleShape::Rect, 0, -15, 8, 10, 0, A, 0.02f,
              sf::Color(120,220,220), ModuleType::Ammo },
            { HVAR_SEED, 12 }),

        ShipModule::Launcher("launcher_int",
            { "Launcher_Int", ModuleShape::Rect, -24, 50, 8, 12, 0, S, 0.05f,
              sf::Color(120,200,255), ModuleType::Attack },
            { LauncherDef::Mission::Interceptor, 0.05f, false, "mag_int",
              { GuidanceMode::ImprovedPN, 5.f, FuzeMode::Contact, 50.f, 5.f, true } }),
        ShipModule::Magazine("mag_int",
            { "Mag_Int", ModuleShape::Rect, 24, 50, 8, 10, 0, A, 0.02f,
              sf::Color(160,180,255), ModuleType::Ammo },
            { KINETIC_INT_SEED, 24 }),
    };

    // ── 火控 / 操控：使用默认值 ──
    return cfg;
}

// ============================================================
// EnemyStandard
// ============================================================

ShipConfig EnemyStandard() {
    ShipConfig cfg;
    cfg.name            = "Enemy Fighter";
    cfg.prefabId        = "enemy_standard";
    cfg.baseClass       = ShipConfig::BaseClass::Rocket;
    cfg.dryMass_kg      = 800000.f;
    cfg.maxAngularVel_dps = 240.f;
    cfg.angularAccel_dps2 = 360.f;
    cfg.blockWidth_m    = 0.1f;    // ★ Enemy: 粗甲块
    cfg.colliderW       = 40.f;
    cfg.colliderH       = 40.f;

    // ── 船壳层 ──
    cfg.layers = {
        { "惠盾", S, 0.02f, false, {
            { -54, -33,  0, 21, 4 },
            { -33,  22, 21, 26, 5 },
            {  22,  53, 26, 17, 3 },
        }},
        { "主装甲", S, 0.1f, false, {
            { -50, -30,  0, 18, 4 },
            { -30,  20, 18, 22, 5 },
            {  20,  50, 22, 14, 3 },
        }},
    };

    // ── 设备模块 ──
    cfg.modules = {
        // 主炮
        ShipModule::Gun("main_gun",
            { "MainGun", ModuleShape::Rect, 0, -35, 5, 6, 0, S, 0.05f,
              sf::Color(255,160,40), ModuleType::Attack },
            { 0.5f, 0.f, {
                { {"AP", S, 0.03f, 0.0453f, 3500.f, sf::Color::Red}, 9999 }
            }}),

        // 近防炮台
        ShipModule::Ciws("ciws",
            { "CIWS", ModuleShape::Rect, 18, 10, 5, 5, 0, A, 0.02f,
              sf::Color(100,255,100), ModuleType::Attack },
            { 0.03f, 2.f, 25.f, CIWS_AMMO, 9999 }),

        // 推进剂罐（role==Hull：敌舰推进剂留在 Rocket 基类，此模块仅装甲装饰）
        ShipModule::Hull("propellant_tank",
            { "PropellantTank", ModuleShape::Rect, 0, 20, 6, 8, 0, S, 0.005f,
              sf::Color(80,220,220), ModuleType::PowerStorage }),

        // 尾焰锚点
        ShipModule::Nozzle("nozzle",
            { "Nozzle", ModuleShape::Trap, 0, 47, 4, 6, 6, S, 0.03f,
              sf::Color(160,160,160), ModuleType::Propulsion }),

        // ── 化学引擎（★ 可摧毁：被击毁 → 停止推进）──
        ShipModule::Engine("engine",
            { "Engine", ModuleShape::Rect, -15, 32, 6, 8, 0, T, 0.08f,
              sf::Color(200,100,200), ModuleType::PowerGen },
            { EngineDef::Type::Chemical, 0.f, 0.f,
              16000000.f, 3000.f, 800000.f }),

        // ── 导弹发射管 + 弹药架（★ 几何为占位，位置待用户修正）──
        ShipModule::Launcher("launcher_asm",
            { "Launcher_ASM", ModuleShape::Rect, 0, -15, 6, 8, 0, S, 0.05f,
              sf::Color(255,200,120), ModuleType::Attack },
            { LauncherDef::Mission::AntiShip, 10.f, false, "mag_asm",
              { GuidanceMode::ImprovedPN, 5.f, FuzeMode::Proximity, 200.f, 10.f, false } }),
        ShipModule::Magazine("mag_asm",
            { "Mag_ASM", ModuleShape::Rect, -15, 0, 5, 6, 0, A, 0.02f,
              sf::Color(120,220,220), ModuleType::Ammo },
            { HVAR_SEED, 9999 }),

        ShipModule::Launcher("launcher_int",
            { "Launcher_Int", ModuleShape::Rect, 15, 0, 5, 6, 0, S, 0.05f,
              sf::Color(120,200,255), ModuleType::Attack },
            { LauncherDef::Mission::Interceptor, 0.3f, false, "mag_int",
              { GuidanceMode::ImprovedPN, 5.f, FuzeMode::Contact, 50.f, 5.f, true } }),
        ShipModule::Magazine("mag_int",
            { "Mag_Int", ModuleShape::Rect, 15, 22, 5, 6, 0, A, 0.02f,
              sf::Color(160,180,255), ModuleType::Ammo },
            { KINETIC_INT_SEED, 9999 }),
    };

    return cfg;
}

}  // namespace PrefabShips
