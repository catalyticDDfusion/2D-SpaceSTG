#include "PrefabShips.h"
#include "../system/weapon/warhead/NuclearWarhead.h"
#include "../system/weapon/warhead/KineticWarhead.h"

namespace PrefabShips {

// ============================================================
// 全局弹药常量
// ============================================================

const NuclearWarhead NUKE_10KT(4.184e13f, 100.f);  // 10 kt TNT, 100 kg 等离子体
// 动能侵彻体: 钢质, Ø20cm (≡导弹 bodyWidth), 5kg → L≈2.04cm
const KineticWarhead KINETIC_WARHEAD(&Materials::STEEL, 0.10f, 0.0204f);

// 反舰导弹 (核战斗部)
const MissileAmmoType HVAR{
    "HVAR", 100.f, 200.f, 150000.f, 5000.f,
    &NUKE_10KT,
    GuidanceMode::ImprovedPN, 5.f,
    FuzeMode::Proximity, 200.f, 10.f,
    &Materials::ALUMINUM, 0.005f, 2.0f, 0.2f, 1, sf::Color::Yellow
};

// 动能拦截弹 (动能战斗部)
const MissileAmmoType KINETIC_INTERCEPTOR{
    "KINETIC_INT", 100.f, 200.f, 150000.f, 6000.f,
    &KINETIC_WARHEAD,
    GuidanceMode::ImprovedPN, 5.f,
    FuzeMode::Contact, 50.f, 5.f,
    &Materials::ALUMINUM, 0.003f, 2.0f, 0.2f, 1, sf::Color::Cyan
};

// ============================================================
// PlayerStandard
// ============================================================

ShipConfig PlayerStandard() {
    ShipConfig cfg;
    cfg.name         = "Standard Cruiser";
    cfg.prefabId     = "player_standard";
    cfg.baseClass    = ShipConfig::BaseClass::Body;
    cfg.dryMass_kg   = 1500000.f;
    cfg.maxAngularVel_dps  = 240.f;
    cfg.angularAccel_dps2  = 360.f;

    // ── 聚变引擎 ──
    cfg.engine.type            = ShipConfig::EngineConfig::Fusion;
    cfg.engine.reactorVolume   = 1000.f;
    cfg.engine.expansionRatio  = 50.f;
    cfg.engine.deutCapacity_kg = 50000.f;
    cfg.engine.h2oCapacity_kg  = 450000.f;

    // ── 主炮 ──
    cfg.guns.push_back({0.05f, {
        {{"AP", &Materials::STEEL, 0.04f, 0.0255f, 20000.f, sf::Color{255, 240, 100}}, 10000}
    }});

    // ── 导弹：双发射器，共用弹匣（容量 20 发 HVAR）──
    cfg.missiles.push_back({0.05f, 12, &HVAR});                  // 发射器 0: ASM (核)
    cfg.missiles.push_back({0.05f, 24, &KINETIC_INTERCEPTOR});  // 发射器 1: 动能拦截弹

    // ── CIWS ──
    cfg.hasCIWS           = true;
    cfg.ciwsClosingTime_s = 4.f;
    cfg.ciwsCooldown_s    = 0.01f;
    cfg.ciwsAmmo          = {"CIWS", &Materials::STEEL, 0.01f, 0.204f, 2000.f, sf::Color::Yellow};
    cfg.ciwsAmmoCapacity  = 5000;

    // ── 装甲 (2 层 + 船体轮廓) ──
    cfg.hasArmor = true;
    cfg.blockWidth_m = 0.01f;  // ★ Player: 精细甲块
    {
        auto& L0 = cfg.armorLayers.emplace_back();
        L0.name        = "惠盾";
        L0.material      = &Materials::STEEL;
        L0.thickness_m = 0.02f;
        L0.isReflective = true;
        L0.hullSections = {
            {  -190,  -148,    0,   36,   5 },
            {  -148,   -53,   36,   54,   6 },
            {   -53,    64,   54,   54,   9 },
            {    64,    94,   54,   72,   5 },
            {    94,   145,   72,   72,   4 },
            {   145,   185,   72,   48,   2 },
        };
    }
    {
        auto& L1 = cfg.armorLayers.emplace_back();
        L1.name        = "主装甲";
        L1.material      = &Materials::STEEL;
        L1.thickness_m = 0.1f;
        L1.isReflective = true;
        L1.hullSections = {
            {  -180,  -140,    0,   30,   5 },
            {  -140,   -50,   30,   45,   6 },
            {   -50,    60,   45,   45,   9 },
            {    60,    90,   45,   60,   5 },
            {    90,   140,   60,   60,   4 },
            {   140,   180,   60,   40,   2 },
        };
    }

    // ── 模块布局 ──
    cfg.modules = {
        { "MainGun",   ModuleShape::Rect,    0,-125,  10, 15,  0, &Materials::STEEL, 0.06f,  sf::Color(255,160,40), ModuleType::Attack },
        { "CIWS_L",    ModuleShape::Rect,  -18,  95,  8, 8,  0, &Materials::ALUMINUM,        0.02f,  sf::Color(100,255,100), ModuleType::Attack },
        { "CIWS_R",    ModuleShape::Rect,   18,  95,  8, 8,  0, &Materials::ALUMINUM,        0.02f,  sf::Color(100,255,100), ModuleType::Attack },
        { "Crew",      ModuleShape::Rect,    0, -85, 12, 20,  0, &Materials::TITANIUM,         0.08f,  sf::Color(80,180,255), ModuleType::Crew },
        { "MainMag",   ModuleShape::Rect,   0, -150, 5, 5,  0, &Materials::ALUMINUM,           0.04f,  sf::Color(200,200,60), ModuleType::Ammo },
        { "CiwsMag",   ModuleShape::Rect,  0, 95, 8, 8,  0, &Materials::ALUMINUM,           0.03f,  sf::Color(200,200,60), ModuleType::Ammo },
        { "DeutTank",  ModuleShape::Rect,  0,  70, 10, 10,  0, &Materials::STEEL, 0.005f, sf::Color(80,220,220), ModuleType::PowerStorage },
        { "H2OTank",   ModuleShape::Rect,  0,  -20, 15, 40,  0, &Materials::ALUMINUM,        0.003f, sf::Color(200,200,220), ModuleType::Propulsion },
        { "Reactor",   ModuleShape::Rect,    0,  130, 22, 22,  0, &Materials::TITANIUM,         0.1f,   sf::Color(200,100,200), ModuleType::PowerGen },
        { "Nozzle",    ModuleShape::Trap,    0, 170,  6,  12, 12, &Materials::STEEL,    0.03f,  sf::Color(160,160,160), ModuleType::Propulsion },
    };

    // ── 乘员 ──
    cfg.hasCrew = true;
    cfg.crewHP  = 100.f;

    // ── 尺寸 ──
    cfg.colliderW = 50.f;
    cfg.colliderH = 100.f;

    return cfg;
}

// ============================================================
// EnemyStandard
// ============================================================

ShipConfig EnemyStandard() {
    ShipConfig cfg;
    cfg.name         = "Enemy Fighter";
    cfg.prefabId     = "enemy_standard";
    cfg.baseClass    = ShipConfig::BaseClass::Rocket;
    cfg.dryMass_kg   = 800000.f;
    cfg.maxAngularVel_dps  = 240.f;
    cfg.angularAccel_dps2  = 360.f;

    // ── 化学引擎 ──
    cfg.engine.type              = ShipConfig::EngineConfig::Chemical;
    cfg.engine.maxThrust_N       = 16000000.f;
    cfg.engine.exhaustVelocity_mps = 3000.f;
    cfg.engine.propellantMass_kg = 800000.f;

    // ── 主炮 ──
    cfg.guns.push_back({0.5f, {
        {{"AP", &Materials::STEEL, 0.03f, 0.0453f, 3500.f, sf::Color::Red}, 9999}
    }});

    // ── 导弹：双发射器，独立弹匣 ──
    cfg.missiles.push_back({10.0f, 9999, &HVAR});                  // 发射器 0: 反舰导弹 (核)
    cfg.missiles.push_back({0.3f,  9999, &KINETIC_INTERCEPTOR});   // 发射器 1: 动能拦截弹

    // ── CIWS ──
    cfg.hasCIWS           = true;
    cfg.ciwsClosingTime_s = 2.f;
    cfg.ciwsCooldown_s    = 0.03f;
    cfg.ciwsAmmo          = {"CIWS", &Materials::STEEL, 0.01f, 0.204f, 2000.f, sf::Color::Yellow};
    cfg.ciwsAmmoCapacity  = 9999;

    // ── 装甲 (2 层 + 船体轮廓) ──
    cfg.hasArmor = true;
    {
        auto& L0 = cfg.armorLayers.emplace_back();
        L0.name        = "惠盾";
        L0.material      = &Materials::STEEL;
        L0.thickness_m = 0.02f;
        L0.hullSections = {
            { -54, -33,  0, 21, 4 },
            { -33,  22, 21, 26, 5 },
            {  22,  53, 26, 17, 3 },
        };
    }
    {
        auto& L1 = cfg.armorLayers.emplace_back();
        L1.name        = "主装甲";
        L1.material      = &Materials::STEEL;
        L1.thickness_m = 0.1f;
        L1.hullSections = {
            { -50, -30,  0, 18, 4 },
            { -30,  20, 18, 22, 5 },
            {  20,  50, 22, 14, 3 },
        };
    }

    // ── 模块布局 ──
    cfg.modules = {
        { "MainGun",  ModuleShape::Rect,  0,-35, 5, 6, 0, &Materials::STEEL, 0.05f, sf::Color(255,160,40), ModuleType::Attack },
        { "CIWS",     ModuleShape::Rect, 18, 10, 5, 5, 0, &Materials::ALUMINUM,        0.02f, sf::Color(100,255,100), ModuleType::Attack },
        { "PropellantTank", ModuleShape::Rect,  0, 20, 6, 8, 0, &Materials::STEEL, 0.005f, sf::Color(80,220,220), ModuleType::PowerStorage },
        { "Nozzle",   ModuleShape::Trap,  0, 47, 4, 6, 6, &Materials::STEEL,    0.03f, sf::Color(160,160,160), ModuleType::Propulsion },
    };

    // ── 碰撞箱 ──
    cfg.colliderW = 40.f;
    cfg.colliderH = 40.f;

    return cfg;
}

}  // namespace PrefabShips
