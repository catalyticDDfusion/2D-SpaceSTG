#include "PropulsionSystem.h"

PropulsionSystem::PropulsionSystem() {
}

// ---- 控制输入 ----

void PropulsionSystem::setThrottle(float t) {
    engine.setThrottle(t);
}

void PropulsionSystem::setAfterburner(float ab) {
    engine.setAfterburner(ab);
}

float PropulsionSystem::getAfterburner() const {
    return m_reactorDead ? 0.f : engine.getAfterburner();
}

// ---- 主更新 ----

EngineConsumption PropulsionSystem::update(float dt, float totalMass,
                                            FluidSystem& fluid,
                                            bool wPressed, bool shiftHeld) {
    // 反应堆被摧毁: 引擎失去动力, 不消耗燃料, 无推力
    if (m_module.destroyed()) {
        m_reactorDead = true;
        m_telemetry = EngineTelemetry{};
        return EngineConsumption{};
    }
    m_reactorDead = false;

    float dRem = fluid.getTotal(FluidType::Deut);
    float hRem = fluid.getTotal(FluidType::H2O);

    EngineConsumption consumed = engine.update(dt, totalMass, dRem, hRem,
                                                wPressed, shiftHeld);

    fluid.draw(FluidType::Deut, consumed.deut_kg);
    fluid.draw(FluidType::H2O, consumed.h2o_kg);

    m_telemetry = engine.getTelemetry();

    return consumed;
}

// ---- 查询 ----

float PropulsionSystem::getThrust() const {
    return m_reactorDead ? 0.f : engine.getThrust();
}

const EngineTelemetry& PropulsionSystem::getTelemetry() const {
    return m_telemetry;
}

void PropulsionSystem::fillExhaustState(ExhaustState& s) const {
    if (m_reactorDead) {
        s = ExhaustState{};   // 死堆: 无尾焰
        return;
    }
    engine.fillExhaustState(s);
}

// ---- 模式控制 ----

void PropulsionSystem::cmdStartup()  { engine.cmdStartup(); }
void PropulsionSystem::cmdStandby()  { engine.cmdStandby(); }
void PropulsionSystem::cmdCombat()   { engine.cmdCombat(); }
void PropulsionSystem::cmdShutdown() { engine.cmdShutdown(); }
void PropulsionSystem::cmdDepress()  { engine.cmdDepress(); }
void PropulsionSystem::cmdHotFlank() { engine.cmdHotFlank(); }
EngineMode PropulsionSystem::getMode() const     { return engine.getMode(); }
const char* PropulsionSystem::getModeName() const { return engine.getModeName(); }

// ---- 引擎初始化 ----

void PropulsionSystem::init(float vol, float er, float exitDia, float dCap, float hCap) {
    engine.init(vol, er, exitDia, dCap, hCap);
}

// ---- 尾焰渲染（转发到引擎内部 JetExhaust）----

void PropulsionSystem::setExhaustPosition(sf::Vector2f p, sf::Vector2f d) {
    engine.setExhaustPosition(p, d);
}

void PropulsionSystem::drawExhaust(sf::RenderTarget& target) {
    // ★ 引擎/反应堆模块被击毁 → 不画尾焰（判据与上面 fillExhaustState 的"死堆: 无尾焰"一致；
    //   m_reactorDead 由 update() 顶部每帧刷新，故击毁当帧即生效）。
    //   为什么必须有这一句：引擎被毁后 FusionEngine::update() 不再运行，而 m_exhaustState
    //   只在 update() 里填充（FusionEngine.cpp:209）⇒ 状态会冻结在"击毁前最后一帧"
    //   （按住 W 时就是满油门的大尾焰）；若渲染照画，就出现"引擎死了尾焰却永不消失"。
    if (m_reactorDead) return;
    engine.drawExhaust(target);
}

void PropulsionSystem::setBloom(BloomRenderer* b) {
    engine.setBloom(b);
}

float PropulsionSystem::getTanO() const { return engine.getTanO(); }
float PropulsionSystem::getTanH() const { return engine.getTanH(); }
