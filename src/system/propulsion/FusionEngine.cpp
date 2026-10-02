#include "FusionEngine.h"
#include "../../../addon/fusion/fusion.hpp"
#include "../../../addon/fusion/nozzle.hpp"
#include "JetExhaust.h"
#include <cmath>
#include <algorithm>

// ★ 原来的 T_OPT（恒定平衡温度）已改为可调成员 m_equilTemp
//   （反应堆栏位的可拖动条调的就是它；范围见 FusionEngine.h 的 EQUIL_TEMP_*）。
static constexpr double T_STANDBY = 20.0;
static constexpr double P_STANDBY = 10e6;
static constexpr double T_PREHEAT = 8.0;
static constexpr double A0        = 1e-4;
static constexpr double EXPANSION = 50.0;

// 尾焰显示半径 = 喷口半径 × 此系数（★ 只影响渲染：R_exit 的唯一消费者是 JetExhaust）。
//   喷口的物理出口面积（exit_area_ → Kn/流态 → 排气速度）不受影响；
//   要改物理口径得动 ShipPlayer 传给 init() 的 exitDiameter。
static constexpr float kPlumeRadiusScale = 2.f;

// ============================================================
// 构造 & 析构
// ============================================================

FusionEngine::FusionEngine()
    : reactor(new Reacter(1000.0))
    // ★ 喷口几何不在此预设: 0 = 未配置, 由 init() 用 Nozzle 模块几何 (setExitDiameter) 填入。
    , nozzle(new FusionNozzle(0.0, 0.85))
    , expansionRatio(EXPANSION)
    , deutCapacity(50000.f), h2oCapacity(450000.f)
    , deutRemain(50000.f), h2oRemain(450000.f)
    , m_goalPressure(P_STANDBY)
    , telemetry()
{}

FusionEngine::~FusionEngine() { delete reactor; delete nozzle; }

void FusionEngine::init(float vol, float expR, float exitDia,
                        float deutCap, float h2oCap) {
    reactor->V = vol;
    expansionRatio = expR;
    nozzle->setExitDiameter(static_cast<double>(exitDia));  // ★ 喷口几何来自 Nozzle 模块
    deutCapacity = deutCap; h2oCapacity = h2oCap;
    deutRemain = deutCap;  h2oRemain  = h2oCap;

    igniteReactor();
    // 初始: SHUTDOWN (冷堆) —— 只预置好点火初值, 等待 STARTUP
    mode = EngineMode::SHUTDOWN;
    cachedThrust = 0.f;
}

// ============================================================
// 点火配方 (init 冷启动 / cmdStartup 复燃共用同一份, 避免两处不同步)
// ============================================================
void FusionEngine::igniteReactor() {
    // 以预热线 T_PREHEAT 点火, 目标是待机工况 P_STANDBY
    double Tk = T_STANDBY * keV_to_J / k_B;
    double nD = P_STANDBY / (2.0 * k_B * Tk);
    double Tp = T_PREHEAT * keV_to_J / k_B;
    double Pi = 2.0 * nD * k_B * Tp;

    reactor->reacterInit(T_PREHEAT, Pi, A0);
    reactor->reacterSetGoal(T_STANDBY, P_STANDBY);
    reactor->reacterSetNozzle(static_cast<double>(expansionRatio), 0.0);
}

// ============================================================
// 控制输入
// ============================================================

void FusionEngine::setThrottle(float t)    { throttle = std::clamp(t, 0.25f, 4.0f); }
void FusionEngine::setAfterburner(float ab) { afterburner = std::clamp(ab, 0.f, 1.f); }

// 平衡温度（反应堆栏位的可拖动条）：只改前馈公式的【基准】，
//   动态目标 m_goalTemp 的算法（前馈 ΔT + 限速阻尼）完全不变。
void FusionEngine::setEquilTemp(double keV) {
    m_equilTemp = std::clamp(keV, EQUIL_TEMP_MIN_KEV, EQUIL_TEMP_MAX_KEV);
}

// ============================================================
// 内部映射
// ============================================================

float FusionEngine::throttleToGoalP(float t) const {
    t = std::clamp(t, 0.25f, 4.0f);
    return std::sqrt(t) * 200e6f;   // sqrt(0.25)=0.5→50MPa, sqrt(4)=2→200MPa
}

float FusionEngine::computeWaterW() const {
    double Pesc = reactor->P_esc;
    if (Pesc <= 0) return 0.f;
    return static_cast<float>(4.0 * Pesc / E_process_H2O);
}

// ============================================================
// 反应堆子步
// ============================================================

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

// ============================================================
// 主更新
// ============================================================

EngineConsumption FusionEngine::update(float dt, float totalMass,
                                        float dRem, float hRem,
                                        bool wPressed, bool shiftHeld) {
    EngineConsumption c;
    deutRemain = dRem;
    h2oRemain  = hRem;

    // --- 0. 死状态不做任何事 ---
    if (mode == EngineMode::SHUTDOWN) {
        cachedThrust = 0.f;
        telemetry = {};
        // ★ 必须在这里显式清尾焰: 本分支提前 return, 走不到第 9 步的
        //   fillExhaustState(m_exhaustState) ⇒ 否则 m_exhaustState 冻结在关机前
        //   最后一帧(active=true), 而 JetExhaust::draw 只看 active ⇒ 尾焰挂在上一帧不灭。
        fillExhaustState(m_exhaustState);
        return c;
    }

    // ★ 泄压（DEPRESS）：引擎把反应堆当黑盒，不做特殊干预。
    //   唯一引擎策略：停止加力（泄压=不加速）。之后照常走正常流程
    //   （注水/步进/喷管换算推力），推力随内压自然衰减。
    if (mode == EngineMode::DEPRESS) {
        afterburner = 0.f;
    }

    // --- 1. 按模式设指令压强 goal_P, 并按压降/升压速率前馈平衡温度 ---
    //   降压(速率<0): 抬温 ΔT = 0.25×速率(keV 每 MPa/s) —— 给聚变自加热留余量、远离冷阱
    //   升压(速率>0): 降温 ΔT = (1/8)×速率, 下限 8 keV —— 抑制升压时的聚变过热(保守)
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

    double goalT = m_equilTemp;   // 基准 = 可调平衡温度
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
        // 防止前馈抬温过快 → T 环猛砍注入 → 聚变把压强顶出峰值。
        // 实测 150MPa/s/kDesc=1.5: 不限→峰值145%; 限 50keV/s → 100%(T 20..25.4)。
        // 但别限太死(≤20keV/s 时前馈到得太晚 → 降压先把 T 抽到冷阱 → 反而崩)。
        constexpr double kTempSlewRate = 150.0;   // keV/s
        double dTmax = kTempSlewRate * static_cast<double>(dt);
        m_goalTemp += std::clamp(goalT - m_goalTemp, -dTmax, dTmax);
    } else {
        m_goalTemp = m_equilTemp;   // STARTUP(闭循环自持爬升)/DEPRESS: 直通, 不受阻尼
    }
    reactor->reacterSetGoal(m_goalTemp, goalP);

    // --- 2. 注水: w = P_esc / E_H2O, flow = afterburner² × w ---
    float waterFlow = 0.f;
    if (wPressed) {
        float w = computeWaterW();
        waterFlow = afterburner * afterburner * w;
    }
    if (h2oRemain <= 0.f) waterFlow = 0.f;
    reactor->reacterSetNozzle(static_cast<double>(expansionRatio),
                              static_cast<double>(waterFlow));

    // --- 3. 反应堆子步 ---
    float dUsed = 0.f;
    if (deutRemain > 0.f) {
        dUsed = runReactorSteps(reactor, dt);
        if (dUsed > deutRemain) dUsed = deutRemain;
    } else {
        // ★ 氘耗尽 → 引擎与反应堆一同泄压（DEPRESS：a=0 停注入，逃逸继续排空等离子体）。
        //   泄压完成后由下方 5b 自动转 SHUTDOWN（冷堆）。不再停在 COMBAT/STANDBY 空转白嫖；
        //   复燃被 STARTUP/STANDBY/COMBAT 入口的"无氘即拒"门锁死 —— 补满燃料后 operator 方能重启。
        if (mode != EngineMode::DEPRESS)
            cmdDepress();
        runReactorSteps(reactor, dt);
        dUsed = 0.f;
    }
    deutRemain -= dUsed;
    c.deut_kg = dUsed;

    // --- 4. 水消耗 ---
    float hUsed = waterFlow * dt;
    if (hUsed > h2oRemain) hUsed = h2oRemain;
    h2oRemain -= hUsed;
    c.h2o_kg = hUsed;

    // --- 5. STARTUP → 起堆完成, 落到请求的档 (默认 STANDBY/IDLE) ---
    if (mode == EngineMode::STARTUP && reactor->mode == ReactorMode::STEADY) {
        mode = m_startupTarget;
    }

    // --- 5b. DEPRESS 泄压完成 → 自动回归 SHUTDOWN（反应堆已自动关机）---
    if (mode == EngineMode::DEPRESS && reactor->mode == ReactorMode::SHUTDOWN) {
        mode = EngineMode::SHUTDOWN;
        cachedThrust = 0.f;
    }

    // --- 6. 喷管 (每帧) ---
    nozzle->setReactorState(*reactor);
    nozzle->compute();
    float rawThrust = static_cast<float>(nozzle->getThrust());
    float rawAccel  = (totalMass > 0.1f) ? rawThrust / totalMass : 0.f;

    // --- 7. afterburner 衰减 (加速度 > 10g) ---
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

    // --- 8. 遥测 ---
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

    // --- 9. 自动填 exhaust state（物理数据）---
    fillExhaustState(m_exhaustState);

    return c;
}

// ============================================================
// 模式控制
// ============================================================

void FusionEngine::beginStartup(EngineMode target) {
    if (deutRemain <= 0.f) return;   // 无氘不能起堆（防空堆白烧 / 枯竭后未补料复燃）
    igniteReactor();                 // 重置到点火初值(冷堆→预热)
    reactor->reacterCtrlTrigger(1);  // STARTUP (a=b=0, 闭口爬升)
    m_startupTarget = target;        // 起堆完成后落到这一档
    mode = EngineMode::STARTUP;
}

void FusionEngine::cmdStartup() {
    if (mode == EngineMode::STARTUP) return;
    beginStartup(EngineMode::STANDBY);
}

void FusionEngine::cmdStandby() {
    if (mode == EngineMode::STANDBY) return;
    if (deutRemain <= 0.f) return;   // 无氘不能维持运行（枯竭闩）
    // ★ 冷堆(非 STEADY)下不允许直接落到稳态, 否则会“续上”关机前的旧状态 → 走起堆
    if (reactor->mode != ReactorMode::STEADY) { beginStartup(EngineMode::STANDBY); return; }
    reactor->reacterCtrlTrigger(2);  // STEADY
    reactor->reacterSetGoal(T_STANDBY, P_STANDBY);
    mode = EngineMode::STANDBY;
}

void FusionEngine::cmdCombat() {
    if (mode == EngineMode::COMBAT) return;
    if (deutRemain <= 0.f) return;   // 无氘不能维持运行（枯竭闩）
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
// 直接落在 COMBAT 稳态工况上，而不是从冷堆点火爬升：
//   reacterInit(m_equilTemp, P0, A0) 一次性把 T/P 置为 平衡温度 / 200 MPa
//   （nD 由 P、T 反算、PI 积分清零、a=a0、b=1）；随后 reacterSetGoal
//   的目标与当前状态完全重合 ⇒ PI 误差为 0。
//   ★ 因为初值就是目标，不会出现 STARTUP→STEADY 交接那种“瞬时到 a=a0,b=1
//   导致 T/P 过冲 → P_esc 尖峰 → 巨型尾焰”的现象（见 fusion.md 稳定性说明）。
// P0 = throttleToGoalP(1.0) = √1 × 200 MPa = 200 MPa（FLANK 档满油门目标）。
void FusionEngine::cmdHotFlank() {
    if (deutRemain <= 0.f) return;   // 无氘不能起堆（与其它 cmd* 同一门锁）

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

// ============================================================
// 燃料
// ============================================================

void FusionEngine::resetFuel() {
    deutRemain = deutCapacity;
    h2oRemain  = h2oCapacity;
}

// ============================================================
// 尾焰渲染数据
// ============================================================
void FusionEngine::fillExhaustState(ExhaustState& s) const {
    // ★ DEPRESS 不再特判：泄压初期有真实推力（残余等离子体排空），
    //   尾焰按 cachedThrust 统一判断
    if (mode == EngineMode::SHUTDOWN) {
        s.active = false;
        return;
    }

    s.ve         = static_cast<float>(nozzle->getExhaustVelocity());
    s.frozenness = static_cast<float>(nozzle->getFrozenness());

    // 独立质量流率: 氘 & 水, 不互相绑定
    s.plasmaFlow = static_cast<float>(nozzle->getMassFlowPlasma());
    s.waterFlow  = static_cast<float>(nozzle->getMassFlowWater());
    s.R_exit     = static_cast<float>(nozzle->getExitRadius()) * kPlumeRadiusScale;
    s.T_mix_K    = static_cast<float>(nozzle->getMixtureTemperature());

    s.active = (cachedThrust > 0.01f);
}

// ============================================================
// 尾焰渲染（附属 JetExhaust）
// ============================================================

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
