#include "Ui.h"
#include "layout/DefaultLayout.h"
#include "Utility.h"
#include <cstdio>

using namespace HUDLayout;

// ============================================================
// LabelGauge
// ============================================================

LabelGauge::LabelGauge(const char* label, float x, float y)
    : m_label(label)
{
    m_text.setPosition(sf::Vector2f(x, y));
}

// ============================================================
// 具体仪表 format
// ============================================================

void FuelGauge::format(const TelemetrySnapshot& snap) {
    char buf[64];
    snprintf(buf, sizeof(buf), "Fuel: %d kg", (int)snap.propellant_kg);
    m_text.setText(buf);
}

void FusionFuelGauge::format(const TelemetrySnapshot& snap) {
    char buf[64];
    snprintf(buf, sizeof(buf), "Fusion Fuel: %d kg", (int)snap.fusionFuel_kg);
    m_text.setText(buf);
}

void ThrustInfoGauge::format(const TelemetrySnapshot& snap) {
    char buf[128];
    snprintf(buf, sizeof(buf), "Thr: %.0f%% | AB: %.0f%% | Flow: %.2f kg/s",
             snap.throttle * 100.f, snap.afterburner * 100.f, snap.massFlow_kgs);
    m_text.setText(buf);
}

void VeGauge::format(const TelemetrySnapshot& snap) {
    char buf[64];
    snprintf(buf, sizeof(buf), "Ve: %.0f m/s", snap.exhaustVel_mps);
    m_text.setText(buf);
}

void ThrustGauge::format(const TelemetrySnapshot& snap) {
    char buf[64];
    snprintf(buf, sizeof(buf), "Thrust: %.0f N", snap.thrust_N);
    m_text.setText(buf);
}

void DebugGauge::format(const TelemetrySnapshot& snap) {
    char buf[128];
    snprintf(buf, sizeof(buf), "Accel: %.2f g | Vel: %.0f m/s",
             snap.accel_gees, snap.speed_mps);
    m_text.setText(buf);
}

// ============================================================
// ReactorStatusPanel
// ============================================================

ReactorStatusPanel::ReactorStatusPanel(float x, float y) {
    m_modeText.setPosition(sf::Vector2f(x, y));
    m_tempText.setPosition(sf::Vector2f(x, y + RIGHT_PANEL_DY));
    m_fuelText.setPosition(sf::Vector2f(x, y + RIGHT_PANEL_DY * 2.f));
}

void ReactorStatusPanel::bind(const TelemetrySnapshot& snap) {
    char buf[256];

    snprintf(buf, sizeof(buf), "MODE: %s", snap.reactorMode);
    m_modeText.setText(buf);

    snprintf(buf, sizeof(buf), "T: %.1f keV  P: %.1f MPa  Pfus: %.1f MW  Water: %.1f kg/s",
             snap.reactorTemp_keV, snap.reactorPressure_MPa,
             snap.fusionPower_MW, snap.waterFlow_kgs);
    m_tempText.setText(buf);

    snprintf(buf, sizeof(buf), "Deut: %.0f/%.0f kg  H2O: %.0f/%.0f kg %s",
             snap.fusionFuel_kg, snap.maxFusionFuel_kg,
             snap.propellant_kg, snap.maxPropellant_kg,
             snap.overloading ? "OVERLOAD!" : "");
    m_fuelText.setText(buf);
}

void ReactorStatusPanel::render(sf::RenderWindow& window) {
    m_modeText.draw(window);
    m_tempText.draw(window);
    m_fuelText.draw(window);
}

// ============================================================
// SliderBankInstrument
// ============================================================

SliderBankInstrument::SliderBankInstrument()
    : m_pwrSlider(25.f, 400.f, 100.f, 200.f, 40.f, "PWR", "400%", "25%", 0)
    , m_abSlider(0.f, 100.f, 0.f, 200.f, 40.f, "AB", "100%", "0%", 0)
    , m_accelSlider(0.f, 10.f, 0.f, 200.f, 40.f, "ACEL", "10g", "0g", 0)
    , m_h2oSlider(0.f, 100.f, 0.f, 200.f, 40.f, "H2O", "100%", "0%", 0)
    , m_deutSlider(0.f, 100.f, 100.f, 200.f, 40.f, "DEUT", "100%", "0%", 0)
{
    const float sX = SLIDER_BASE_X;
    const float sY = SLIDER_BASE_Y;
    const float sG = SLIDER_GAP;
    m_pwrSlider.setPosition(sf::Vector2f(sX, sY));
    m_abSlider.setPosition(sf::Vector2f(sX + sG, sY));
    m_accelSlider.setPosition(sf::Vector2f(sX + sG * 2.f, sY));
    m_h2oSlider.setPosition(sf::Vector2f(sX + sG * 3.f, sY));
    m_deutSlider.setPosition(sf::Vector2f(sX + sG * 4.f, sY));
}

void SliderBankInstrument::bind(const TelemetrySnapshot& snap) {
    m_pwrVal   = snap.throttle * 100.f;
    m_abVal    = snap.afterburner * 100.f;
    m_accelVal = snap.accel_gees;
    m_h2oVal   = (snap.maxPropellant_kg > 0.001f)
               ? (snap.propellant_kg / snap.maxPropellant_kg * 100.f) : 0.f;
    m_deutVal  = (snap.maxFusionFuel_kg > 0.001f)
               ? (snap.fusionFuel_kg / snap.maxFusionFuel_kg * 100.f) : 0.f;
}

void SliderBankInstrument::render(sf::RenderWindow& window) {
    m_pwrSlider.render(window, m_pwrVal);
    m_abSlider.render(window, m_abVal);
    m_accelSlider.render(window, m_accelVal);
    m_h2oSlider.render(window, m_h2oVal);
    m_deutSlider.render(window, m_deutVal);
}

// ============================================================
// ReactorButtonControl
// ============================================================

ReactorButtonControl::ReactorButtonControl(float x0, float y) {
    const float w = BTN_W;
    const float h = BTN_H;
    const float g = BTN_GAP;

    auto mkBtn = [&](Button& b, const char* label, float x,
                     sf::Color hov, sf::Color prs) {
        b.setText(label);
        b.setPosition(sf::Vector2f(x, y));
        b.setSize(sf::Vector2f(w, h));
        b.setColors(BTN_IDLE, hov, prs);
    };

    mkBtn(m_btnStartup,  "STARTUP",  x0,            BTN_START_HOVER,  BTN_START_PRESS);
    mkBtn(m_btnStandby,  "STANDBY",  x0 + (w+g),    BTN_START_HOVER,  BTN_START_PRESS);
    mkBtn(m_btnCombat,   "COMBAT",   x0 + (w+g)*2.f, BTN_COMBAT_HOVER, BTN_COMBAT_PRESS);
    mkBtn(m_btnShutdown, "SHUTDOWN", x0 + (w+g)*3.f, BTN_DANGER_HOVER, BTN_DANGER_PRESS);
    mkBtn(m_btnDepress,  "DEPRESS",  x0 + (w+g)*4.f, BTN_DANGER_HOVER, BTN_DANGER_PRESS);

    m_btnStartup.setCallback([this]()  { if (m_queue) m_queue->push(UICommandType::ReactorStartup); });
    m_btnStandby.setCallback([this]()  { if (m_queue) m_queue->push(UICommandType::ReactorStandby); });
    m_btnCombat.setCallback([this]()   { if (m_queue) m_queue->push(UICommandType::ReactorCombat); });
    m_btnShutdown.setCallback([this]() { if (m_queue) m_queue->push(UICommandType::ReactorShutdown); });
    m_btnDepress.setCallback([this]()  { if (m_queue) m_queue->push(UICommandType::ReactorDepress); });
}

void ReactorButtonControl::handleEvent(const sf::Event& event,
                                        const sf::RenderWindow& window,
                                        CommandQueue& cmdQueue) {
    m_queue = &cmdQueue;
    m_btnStartup.handleEvent(event, window);
    m_btnStandby.handleEvent(event, window);
    m_btnCombat.handleEvent(event, window);
    m_btnShutdown.handleEvent(event, window);
    m_btnDepress.handleEvent(event, window);
}

void ReactorButtonControl::render(sf::RenderWindow& window) {
    m_btnStartup.render(window);
    m_btnStandby.render(window);
    m_btnCombat.render(window);
    m_btnShutdown.render(window);
    m_btnDepress.render(window);
}

// ============================================================
// GameUI
// ============================================================

GameUI::GameUI() {
    float rowY = LEFT_READOUT_Y0;
    const float dy = LEFT_READOUT_DY;
    const float lx = LEFT_READOUT_X;

    m_fuelGauge       = std::make_unique<FuelGauge>(lx, rowY); rowY += dy;
    m_fusionGauge     = std::make_unique<FusionFuelGauge>(lx, rowY); rowY += dy;
    m_thrustInfoGauge = std::make_unique<ThrustInfoGauge>(lx, rowY); rowY += dy;
    m_veGauge         = std::make_unique<VeGauge>(lx, rowY); rowY += dy;
    m_thrustGauge     = std::make_unique<ThrustGauge>(lx, rowY); rowY += dy;
    m_debugGauge      = std::make_unique<DebugGauge>(lx, rowY);

    m_leftPanel.instruments().push_back(std::move(m_fuelGauge));
    m_leftPanel.instruments().push_back(std::move(m_fusionGauge));
    m_leftPanel.instruments().push_back(std::move(m_thrustInfoGauge));
    m_leftPanel.instruments().push_back(std::move(m_veGauge));
    m_leftPanel.instruments().push_back(std::move(m_thrustGauge));
    m_leftPanel.instruments().push_back(std::move(m_debugGauge));

    m_sliderBank = std::make_unique<SliderBankInstrument>();
    m_sliderPanel.instruments().push_back(std::move(m_sliderBank));

    m_reactorStatus  = std::make_unique<ReactorStatusPanel>(RIGHT_PANEL_X, RIGHT_PANEL_Y0);
    m_reactorButtons = std::make_unique<ReactorButtonControl>(BTN_X0, BTN_ROW_Y);
    m_rightPanel.instruments().push_back(std::move(m_reactorStatus));
    m_rightPanel.controls().push_back(std::move(m_reactorButtons));

    m_fpsText.setPosition(sf::Vector2f(FPS_DISPLAY_X, FPS_DISPLAY_Y));
    m_fpsText.setText("FPS: --");
}

void GameUI::update(const TelemetrySnapshot& snap) {
    m_leftPanel.bind(snap);
    m_sliderPanel.bind(snap);
    m_rightPanel.bind(snap);
}

void GameUI::render(sf::RenderWindow& window) {
    m_leftPanel.render(window);
    m_sliderPanel.render(window);
    m_rightPanel.render(window);
    m_fpsText.draw(window);
}

void GameUI::setFPS(float fps) {
    char buf[16];
    snprintf(buf, sizeof(buf), "FPS: %d", static_cast<int>(fps));
    m_fpsText.setText(buf);
}

void GameUI::handleEvent(const sf::Event& event, const sf::RenderWindow& window) {
    m_rightPanel.handleEvent(event, window, m_cmdQueue);
}
