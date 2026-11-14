#include "FusionEngine.h"
#include "../../../addon/fusion/fusion.hpp"
#include "../../../addon/fusion/nozzle.hpp"
#include "JetExhaust.h"
#include <cmath>
#include <algorithm>

static constexpr double T_STANDBY = 20.0;
static constexpr double P_STANDBY = 10e6;
static constexpr double T_PREHEAT = 8.0;
static constexpr double A0        = 1e-4;
static constexpr double EXPANSION = 50.0;

// 尾焰显示半径 = 喷口半径 × 此系数（★ 只影响渲染：R_exit 的唯一消费者是 JetExhaust）。
static constexpr float kPlumeRadiusScale = 2.f;


FusionEngine::FusionEngine()
    : reactor(std::make_unique<Reacter>(1000.0))
    // ★ 喷口几何不在此预设: 0 = 未配置, 由 init() 用 Nozzle 模块几何 (setExitDiameter) 填入。
    , nozzle(std::make_unique<FusionNozzle>(0.0, 0.85))
    , expansionRatio(EXPANSION)
    , deutCapacity(50000.f), h2oCapacity(450000.f)
    , deutRemain(50000.f), h2oRemain(450000.f)
    , m_goalPressure(P_STANDBY)
    , telemetry()
{}

FusionEngine::~FusionEngine() = default;

void FusionEngine::init(float vol, float expR, float exitDia,
                        float deutCap, float h2oCap) {
    reactor->V = vol;
    expansionRatio = expR;
    nozzle->setExitDiameter(static_cast<double>(exitDia));
    deutCapacity = deutCap; h2oCapacity = h2oCap;
    deutRemain = deutCap;  h2oRemain  = h2oCap;

    igniteReactor();
    mode = EngineMode::SHUTDOWN;
    cachedThrust = 0.f;
}

void FusionEngine::igniteReactor() {
    double Tk = T_STANDBY * keV_to_J / k_B;
    double nD = P_STANDBY / (2.0 * k_B * Tk);
    double Tp = T_PREHEAT * keV_to_J / k_B;
    double Pi = 2.0 * nD * k_B * Tp;

    reactor->reacterInit(T_PREHEAT, Pi, A0);
    reactor->reacterSetGoal(T_STANDBY, P_STANDBY);
    reactor->reacterSetNozzle(static_cast<double>(expansionRatio), 0.0);
}


void FusionEngine::setThrottle(float t)    { throttle = std::clamp(t, 0.25f, 4.0f); }
void FusionEngine::setAfterburner(float ab) { afterburner = std::clamp(ab, 0.f, 1.f); }

void FusionEngine::setEquilTemp(double keV) {
    m_equilTemp = std::clamp(keV, EQUIL_TEMP_MIN_KEV, EQUIL_TEMP_MAX_KEV);
}


float FusionEngine::throttleToGoalP(float t) const {
    t = std::clamp(t, 0.25f, 4.0f);
    return std::sqrt(t) * 200e6f;   // sqrt(0.25)=0.5→50MPa, sqrt(4)=2→200MPa
}

float FusionEngine::computeWaterW() const {
    double Pesc = reactor->P_esc;
    if (Pesc <= 0) return 0.f;
    return static_cast<float>(4.0 * Pesc / E_process_H2O);
}


static float runReactorSteps(Reacter* r, float dt) {
    int steps = static_cast<int>(std::ceil(dt / 0.002));
    steps = std::clamp(steps, 1, 50);  // 配合 dt cap 0.1s → max 2ms/步
    float sdt = dt / static_cast<float>(steps);
    float dTot = 0.f;
    for (int i = 0; i < steps; i++) {
        r->reacterForward(static_cast<double>(sdt));
        dTot += static_cast<float>(r->mass_flow_inj * static_cast<double>(sdt));
    }
    return dTot;
}


EngineConsumption FusionEngine::update(float dt, float totalMass,
                                        float dRem, float hRem,
                                        bool wPressed, bool shiftHeld) {
    EngineConsumption c;
    deutRemain = dRem;
    h2oRemain  = hRem;

    if (mode == EngineMode::SHUTDOWN) {
        cachedThrust = 0.f;
        telemetry = {};
        fillExhaustState(m_exhaustState);
        return c;
    }

    if (mode == EngineMode::DEPRESS) {
        afterburner = 0.f;
    }

    // --- 1. 按模式设指令压强 goal_P, 并按压降/升压速率前馈平衡温度 ---
    //   仅 COMBAT/STANDBY(开环) 参与; STARTUP(闭口自持爬升)/DEPRESS 不参与。
    const double prevGoal = m_goalPressure;
    double goalP;
    
    if (mode == EngineMode::COMBAT) {
        m_goalPressure = static_cast<double>(throttleToGoalP(throttle));  // Z/X 已限速
    } else if (mode == EngineMode::STANDBY) {
        constexpr double kGoalPDownRate = 300e6;   // Pa/s = 300 MPa/s
        if (m_goalPressure > P_STANDBY)
            m_goalPressure = std::max(P_STANDBY, m_goalPressure - kGoalPDownRate * static_cast<double>(dt));
        else
            m_goalPressure = P_STANDBY;
    } else {
        m_goalPressure = P_STANDBY;   // STARTUP / DEPRESS: 固定目标, 不参与前馈
    }
    goalP = m_goalPressure;

    double goalT = m_equilTemp;
    if (mode == EngineMode::COMBAT || mode == EngineMode::STANDBY) {
        // 指令压强变化速率(MPa/s, 有符号), 限幅到 Z/X 油门能产生的最大速率, 防模式切换的帧级跳变
        double rate_MPa_s = std::clamp((m_goalPressure - prevGoal) / static_cast<double>(dt) / 1e6,
                                       -200.0, 200.0);
        constexpr double kDescendFeed = 1.f;      // 压降抬温系数 (keV 每 MPa/s)
        constexpr double kRiseFeed    = 1.0 / 4.0; // 升压降温系数
        constexpr double kRiseFloor_keV = 8.0;     // 升压降温下限
        if (rate_MPa_s < 0.0) {
            goalT = m_equilTemp + kDescendFeed * (-rate_MPa_s);
        } else if (rate_MPa_s > 0.0) {
            goalT = std::max(kRiseFloor_keV, m_equilTemp - kRiseFeed * rate_MPa_s);
        }
        // —— 温度目标变化速率阻尼(升/降温都限速) ——
        constexpr double kTempSlewRate = 150.0;   // keV/s
        double dTmax = kTempSlewRate * static_cast<double>(dt);
        m_goalTemp += std::clamp(goalT - m_goalTemp, -dTmax, dTmax);
    } else {
        m_goalTemp = m_equilTemp;   // STARTUP(闭循环自持爬升)/DEPRESS: 直通, 不受阻尼
    }
    reactor->reacterSetGoal(m_goalTemp, goalP);

    float waterFlow = 0.f;
    if (wPressed) {
        float w = computeWaterW();
        waterFlow = afterburner * afterburner * w;
    }
    if (h2oRemain <= 0.f) waterFlow = 0.f;
    reactor->reacterSetNozzle(static_cast<double>(expansionRatio),
                              static_cast<double>(waterFlow));

    float dUsed = 0.f;
    if (deutRemain > 0.f) {
        dUsed = runReactorSteps(reactor.get(), dt);
        if (dUsed > deutRemain) dUsed = deutRemain;
    } else {
        // ★ 氘耗尽 → 引擎与反应堆一同泄压（DEPRESS：a=0 停注入，逃逸继续排空等离子体）。
        if (mode != EngineMode::DEPRESS)
            cmdDepress();
        runReactorSteps(reactor.get(), dt);
        dUsed = 0.f;
    }
    deutRemain -= dUsed;
    c.deut_kg = dUsed;

    float hUsed = waterFlow * dt;
    if (hUsed > h2oRemain) hUsed = h2oRemain;
    h2oRemain -= hUsed;
    c.h2o_kg = hUsed;

    if (mode == EngineMode::STARTUP && reactor->mode == ReactorMode::STEADY) {
        mode = m_startupTarget;
    }

    if (mode == EngineMode::DEPRESS && reactor->mode == ReactorMode::SHUTDOWN) {
        mode = EngineMode::SHUTDOWN;
        cachedThrust = 0.f;
    }

    nozzle->setReactorState(*reactor);
    nozzle->compute();
    float rawThrust = static_cast<float>(nozzle->getThrust());
    float rawAccel  = (totalMass > 0.1f) ? rawThrust / totalMass : 0.f;

    c.crew_dmg = 0.f;
    telemetry.overloading = false;
    if (rawAccel > 98.f) {
        if (shiftHeld) {
            telemetry.overloading = true;
            c.crew_dmg = (rawAccel - 98.f) * dt;
        } else {
            // ★ 按秒衰减而非逐帧：帧率无关（60fps 下每帧约 0.98）
            afterburner *= std::pow(0.98f, dt * 60.f);
            if (afterburner < 1e-4f) afterburner = 0.f;
        }
    }

    cachedThrust = rawThrust;

    telemetry.exhaustVelocity = static_cast<float>(nozzle->getExhaustVelocity());
    telemetry.thrustForce     = rawThrust;
    telemetry.massFlowRate    = static_cast<float>(nozzle->getMassFlowTotal());
    telemetry.acceleration    = rawAccel;
    telemetry.fusionPower     = static_cast<float>(reactor->P_fus);
    telemetry.fusionPowerDD   = static_cast<float>(reactor->P_DD1 + reactor->P_DD2);
    telemetry.fusionPowerDT   = static_cast<float>(reactor->P_DT);
    telemetry.fusionPowerDHe3 = static_cast<float>(reactor->P_DHe3);
    telemetry.fusionFuelFlow  = static_cast<float>(reactor->mass_flow_inj);
    telemetry.goalPressure    = static_cast<float>(goalP);
    telemetry.currentTemp     = static_cast<float>(reactor->T_keV);
    telemetry.currentPressure = static_cast<float>(reactor->P);
    telemetry.waterFlow       = waterFlow;
    telemetry.startupDone     = (mode == EngineMode::STANDBY || mode == EngineMode::COMBAT);

    fillExhaustState(m_exhaustState);

    return c;
}


void FusionEngine::beginStartup(EngineMode target) {
    if (deutRemain <= 0.f) return;
    igniteReactor();                 // 重置到点火初值(冷堆→预热)
    reactor->reacterCtrlTrigger(1);  // STARTUP (a=b=0, 闭口爬升)
    m_startupTarget = target;
    mode = EngineMode::STARTUP;
}

void FusionEngine::cmdStartup() {
    if (mode == EngineMode::STARTUP) return;
    beginStartup(EngineMode::STANDBY);
}

void FusionEngine::cmdStandby() {
    if (mode == EngineMode::STANDBY) return;
    if (deutRemain <= 0.f) return;
    // ★ 冷堆(非 STEADY)下不允许直接落到稳态, 否则会“续上”关机前的旧状态 → 走起堆
    if (reactor->mode != ReactorMode::STEADY) { beginStartup(EngineMode::STANDBY); return; }
    reactor->reacterCtrlTrigger(2);  // STEADY
    reactor->reacterSetGoal(T_STANDBY, P_STANDBY);
    mode = EngineMode::STANDBY;
}

void FusionEngine::cmdCombat() {
    if (mode == EngineMode::COMBAT) return;
    if (deutRemain <= 0.f) return;
    // ★ 冷堆下不允许直接落到稳态 → 先起堆, 完成后自动落到 COMBAT
    if (reactor->mode != ReactorMode::STEADY) { beginStartup(EngineMode::COMBAT); return; }
    reactor->reacterCtrlTrigger(2);  // STEADY
    mode = EngineMode::COMBAT;
}

void FusionEngine::cmdShutdown() {
    reactor->reacterShutdown();
    mode = EngineMode::SHUTDOWN;
    cachedThrust = 0.f;
}

void FusionEngine::cmdDepress() {
    reactor->reacterCtrlTrigger(3);
    mode = EngineMode::DEPRESS;
}

// ============================================================
// 关卡初始化: 反应堆热启（FLANK + 预加压）
// ============================================================
// P0 = throttleToGoalP(1.0) = √1 × 200 MPa = 200 MPa（FLANK 档满油门目标）。
void FusionEngine::cmdHotFlank() {
    if (deutRemain <= 0.f) return;

    const double P0 = static_cast<double>(throttleToGoalP(1.0f));
    reactor->reacterInit(m_equilTemp, P0, A0);
    reactor->reacterSetGoal(m_equilTemp, P0);
    reactor->reacterSetNozzle(static_cast<double>(expansionRatio), 0.0);
    reactor->reacterCtrlTrigger(2);  // STEADY: PI 接管

    throttle = 1.0f;                 // 保证 update() 每帧 goalP == 200 MPa
    mode = EngineMode::COMBAT;       // 玩家可见名 = FLANK
}

const char* FusionEngine::getModeName() const {
    // ★ 这些串是【玩家可见文字】：车钟 bind() 拿 snap.reactorMode 与档位标签字符串比对，
    //   改名必须与 src/ui/ReactorTelegraph.cpp 的 kSlots 成对改，否则游标失位。
    //   （内部标识符/枚举仍叫 STANDBY·COMBAT，只改显示名：IDLE·FULL）
    switch (mode) {
        case EngineMode::SHUTDOWN: return "SHUTDOWN";
        case EngineMode::STARTUP:  return "STARTUP";
        case EngineMode::STANDBY:  return "IDLE";
        case EngineMode::COMBAT:   return "FLANK";
        case EngineMode::DEPRESS:  return "DEPRESS";
        default:                   return "???";
    }
}


void FusionEngine::resetFuel() {
    deutRemain = deutCapacity;
    h2oRemain  = h2oCapacity;
}

void FusionEngine::fillExhaustState(ExhaustState& s) const {
    if (mode == EngineMode::SHUTDOWN) {
        s.active = false;
        return;
    }

    s.ve         = static_cast<float>(nozzle->getExhaustVelocity());
    s.frozenness = static_cast<float>(nozzle->getFrozenness());

    s.plasmaFlow = static_cast<float>(nozzle->getMassFlowPlasma());
    s.waterFlow  = static_cast<float>(nozzle->getMassFlowWater());
    s.R_exit     = static_cast<float>(nozzle->getExitRadius()) * kPlumeRadiusScale;
    s.T_mix_K    = static_cast<float>(nozzle->getMixtureTemperature());

    s.active = (cachedThrust > 0.01f);
}


void FusionEngine::setExhaustPosition(sf::Vector2f nozzlePos, sf::Vector2f direction) {
    m_exhaustState.nozzlePos = nozzlePos;
    m_exhaustState.direction = direction;
}

void FusionEngine::drawExhaust(sf::RenderTarget& target) {
    m_exhaust.setState(m_exhaustState);
    m_exhaust.draw(target);
}

float FusionEngine::getTanO() const { return m_exhaust.getTanO(); }
float FusionEngine::getTanH() const { return m_exhaust.getTanH(); }
