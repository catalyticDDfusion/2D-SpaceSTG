#pragma once
#include <SFML/System/Vector2.hpp>
#include "JetExhaust.h"          // ExhaustState
#include <vector>

class Reacter;
class FusionNozzle;
class BloomRenderer;

// ============================================================
// 引擎遥测数据 (供 HUD 读取)
// ============================================================
struct EngineTelemetry {
    float exhaustVelocity = 0.f;
    float thrustForce     = 0.f;
    float massFlowRate    = 0.f;
    float acceleration    = 0.f;
    float fusionPower     = 0.f;
    // 分反应功率 (W)：DD 两分支已合并（E_DD1≠E_DD2，故是 P_DD1+P_DD2 而非某一个×2）
    float fusionPowerDD   = 0.f;
    float fusionPowerDT   = 0.f;
    float fusionPowerDHe3 = 0.f;
    float fusionFuelFlow  = 0.f;
    float goalPressure    = 0.f;
    float currentTemp     = 0.f;
    float currentPressure = 0.f;
    float waterFlow       = 0.f;   // 当前注水率 (kg/s)
    bool  startupDone     = false; // STARTUP→STANDBY 自动完成?
    bool  overloading     = false;
};

// ============================================================
// 引擎运行模式
// ============================================================
enum class EngineMode {
    SHUTDOWN = 0,  // 冷堆
    STARTUP  = 1,  // 起堆中 (反应堆 STARTUP 模式)
    STANDBY  = 2,  // 待机 (反应堆 STEADY, 固定 10MPa)
    COMBAT   = 3,  // 战斗 (反应堆 STEADY, Z/X 调压强)
    DEPRESS  = 4   // 紧急泄压
};

// ============================================================
// 单帧消耗报告
// ============================================================
struct EngineConsumption {
    float deut_kg  = 0.f;
    float h2o_kg   = 0.f;
    float crew_dmg = 0.f;
};

// ============================================================
// FusionEngine
// ============================================================
class FusionEngine {
public:
    FusionEngine();
    ~FusionEngine();

    // 装配期初始化 (参数全部来自模块几何/储罐, 见 ShipHardware::Build):
    //   反应堆容积 (Engine 模块) / 膨胀比 (Engine 模块) / 喷口出口直径 (Nozzle 模块)
    //   / 氘、水容量 (Tank 模块)
    void init(float reactorVolume, float expansionRatio, float exitDiameter_m,
              float deutCapacity_kg, float h2oCapacity_kg);

    // --- 每帧控制输入 ---
    void setThrottle(float t);
    void setAfterburner(float ab);
    float getAfterburner() const { return afterburner; }

    // --- 主更新 (每帧必调) ---
    EngineConsumption update(float dt, float totalMass,
                             float deutRemaining, float h2oRemaining,
                             bool wPressed, bool shiftHeld);

    // --- 模式控制 ---
    void cmdStartup();
    void cmdStandby();
    void cmdCombat();
    void cmdShutdown();
    void cmdDepress();
    // ★ 关卡初始化：反应堆热启 —— 直接落在 FLANK(COMBAT) 稳态
    //   （T = T_OPT = 20 keV、P = 满油门目标 200 MPa），跳过 STARTUP 冷堆爬升。
    //   与其它 cmd* 一致：无氘则拒绝。
    void cmdHotFlank();
    EngineMode getMode() const       { return mode; }
    const char* getModeName() const;

    // --- 推力查询 ---
    float getThrust() const          { return cachedThrust; }

    // --- 遥测 ---
    const EngineTelemetry& getTelemetry() const { return telemetry; }

    // --- 尾焰渲染数据 ---
    void fillExhaustState(ExhaustState& s) const;

    void  resetFuel();

    // ── 平衡温度（反应堆栏位的可拖动条）──
    //   只改【恒定平衡温度】基准，不改每帧算出的动态目标 m_goalTemp。
    //   可调范围也在这里（反应堆栏位拖动条与引擎共用同一份）。
    static constexpr double EQUIL_TEMP_MIN_KEV = 10.0;  // 下限
    static constexpr double EQUIL_TEMP_MAX_KEV = 80.0;  // 上限
    void   setEquilTemp(double keV);                    // 内部 clamp 到上面范围
    double equilTemp() const { return m_equilTemp; }

    // --- 尾焰渲染（引擎内部管理附属 JetExhaust）---
    void setExhaustPosition(sf::Vector2f nozzlePos, sf::Vector2f direction);
    // 尾焰遮挡(阴影): 世界遮挡列表指针 (转发给内部 JetExhaust)
    void setExhaustOccluders(const std::vector<ExhaustOccluder>* occluders) { m_exhaust.setOccluders(occluders); }
    void drawExhaust(sf::RenderTarget& target);
    void setBloom(BloomRenderer* b) { m_exhaust.setBloom(b); }
    float getTanO() const;
    float getTanH() const;

private:
    float throttleToGoalP(float t) const;
    float computeWaterW() const;      // w = P_esc / E_H2O

    // 点火配方: 冷堆初值 + 待机目标 + 喷管参数。init() 冷启动与 cmdStartup() 复燃共用。
    void igniteReactor();

    // 从冷堆起堆, 起堆完成后落到 target 档 (cmdStartup/cmdStandby/cmdCombat 共用)
    void beginStartup(EngineMode target);

    Reacter*      reactor;
    FusionNozzle* nozzle;

    EngineMode mode = EngineMode::SHUTDOWN;
    // 起堆完成后要落到哪个档(默认 IDLE); 见 beginStartup()
    EngineMode m_startupTarget = EngineMode::STANDBY;

    float expansionRatio;
    float deutCapacity, h2oCapacity;
    float throttle    = 1.0f;
    float afterburner = 0.f;
    float deutRemain, h2oRemain;
    float cachedThrust = 0.f;
    // 目标压强的实际施加值(Pa): COMBAT 直接跟油门, 切出到 STANDBY 时按限速向下缓降
    double m_goalPressure = 10e6;
    // 目标温度的实际施加值(keV): 前馈抬/降温后再按 kTempSlewRate 限速(阻尼, 防压强峰值)
    double m_goalTemp = 20.0;
    // 恒定平衡温度(keV): 前馈公式的基准（可拖动条调的就是它）
    double m_equilTemp = 20.0;

    EngineTelemetry telemetry;

    // 尾焰（附属）
    JetExhaust   m_exhaust;
    ExhaustState m_exhaustState;
};
