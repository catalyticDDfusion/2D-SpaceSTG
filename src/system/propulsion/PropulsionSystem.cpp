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


EngineConsumption PropulsionSystem::update(float dt, float totalMass,
                                            FluidSystem& fluid,
                                            bool wPressed, bool shiftHeld) {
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


float PropulsionSystem::getThrust() const {
    return m_reactorDead ? 0.f : engine.getThrust();
}

const EngineTelemetry& PropulsionSystem::getTelemetry() const {
    return m_telemetry;
}

void PropulsionSystem::fillExhaustState(ExhaustState& s) const {
    if (m_reactorDead) {
        s = ExhaustState{};
        return;
    }
    engine.fillExhaustState(s);
}


void PropulsionSystem::cmdStartup()  { engine.cmdStartup(); }
void PropulsionSystem::cmdStandby()  { engine.cmdStandby(); }
void PropulsionSystem::cmdCombat()   { engine.cmdCombat(); }
void PropulsionSystem::cmdShutdown() { engine.cmdShutdown(); }
void PropulsionSystem::cmdDepress()  { engine.cmdDepress(); }
void PropulsionSystem::cmdHotFlank() { engine.cmdHotFlank(); }
EngineMode PropulsionSystem::getMode() const     { return engine.getMode(); }
const char* PropulsionSystem::getModeName() const { return engine.getModeName(); }


void PropulsionSystem::init(float vol, float er, float exitDia, float dCap, float hCap) {
    engine.init(vol, er, exitDia, dCap, hCap);
}


void PropulsionSystem::setExhaustPosition(sf::Vector2f p, sf::Vector2f d) {
    engine.setExhaustPosition(p, d);
}

void PropulsionSystem::drawExhaust(sf::RenderTarget& target) {
    if (m_reactorDead) return;
    engine.drawExhaust(target);
}

float PropulsionSystem::getTanO() const { return engine.getTanO(); }
float PropulsionSystem::getTanH() const { return engine.getTanH(); }
