#include "Ui.h"
#include "layout/DefaultLayout.h"
#include "Utility.h"
#include <cstdio>

using namespace HUDLayout;

// ============================================================
// ReactorParamsInstrument（左上角：消耗品 + 反应堆参数）
// ============================================================

ReactorParamsInstrument::ReactorParamsInstrument(float x, float y)
    : m_h2oSlider(0.f, 100.f, 0.f, SLIDER_BAR_W, SLIDER_BAR_H, "H2O", "100%", "0%", 0,
                  false, SLIDER_BAR, SLIDER_BACKING)
    , m_deutSlider(0.f, 100.f, 100.f, SLIDER_BAR_W, SLIDER_BAR_H, "DEUT", "100%", "0%", 0,
                   false, SLIDER_BAR, SLIDER_BACKING)
    , m_waterFlow(-1, 3, SLIDER_BAR_W, 16.f, "fH2O", false, SLIDER_BAR, SLIDER_BACKING)
    , m_deutFlow(-4, 0, SLIDER_BAR_W, 16.f, "fDEUT",  false, SLIDER_BAR, SLIDER_BACKING)
    , m_massFlow(-4, 3, SLIDER_BAR_W, 16.f, "flow",  false, SLIDER_BAR, SLIDER_BACKING)
    , m_power(6, 12, SLIDER_BAR_W, 16.f, "PWR",    false, SLIDER_BAR, SLIDER_BACKING)
    , m_pressure(5, 9, SLIDER_BAR_W, 16.f, "PRES", false, SLIDER_BAR, SLIDER_BACKING)
    , m_kevSlider(0.f, 40.f, 0.f, SLIDER_BAR_W, SLIDER_BAR_H, "TEMP", "40", "0", 0,
                  false, SLIDER_BAR, SLIDER_BACKING)
{
    m_kevSlider.setShowValue(false);   // 无数值读数，只留血条
    // 左上角：自上而下位移排布（固定布局，不做动态适配）
    float yy = y;
    float dy = 70.f;
    const float dx = x;
    m_h2oSlider.setPosition(sf::Vector2f(dx, yy));              yy += dy;
    m_deutSlider.setPosition(sf::Vector2f(dx, yy));             yy += dy;
    m_waterFlow.setPosition(sf::Vector2f(dx, yy));              yy += dy;
    m_deutFlow.setPosition(sf::Vector2f(dx, yy));               yy += dy;
    m_massFlow.setPosition(sf::Vector2f(dx, yy));               yy += dy;
    m_power.setPosition(sf::Vector2f(dx, yy));                  yy += dy;
    m_pressure.setPosition(sf::Vector2f(dx, yy));               yy += dy;
    m_kevSlider.setPosition(sf::Vector2f(dx, yy));
}

void ReactorParamsInstrument::bind(const TelemetrySnapshot& snap) {
    // 储量（线性 0..100%）
    m_h2oVal   = (snap.maxPropellant_kg > 0.001f)
               ? (snap.propellant_kg / snap.maxPropellant_kg * 100.f) : 0.f;
    m_deutVal  = (snap.maxFusionFuel_kg > 0.001f)
               ? (snap.fusionFuel_kg / snap.maxFusionFuel_kg * 100.f) : 0.f;
    m_h2oRaw_kg  = snap.propellant_kg;
    m_deutRaw_kg = snap.fusionFuel_kg;

    // 对数流率/功率/压强（LogBar 内部取 log10，传原始值）
    // 功率/压强转基本单位(W/Pa)：Prefix 自动加 k/M/G 前缀，避免 MW 上再叠前缀
    m_waterFlow_kgs = snap.waterFlow_kgs;
    m_deutFlow_kgs  = snap.deutFlow_kgs;
    m_massFlow_kgs  = snap.massFlow_kgs;
    m_power_W       = snap.fusionPower_MW   * 1e6f;
    m_pressure_Pa   = snap.reactorPressure_MPa * 1e6f;
    m_tempKeV       = snap.reactorTemp_keV;
    m_overloading   = snap.overloading;
    // 过载警示：血条转危险红（无数值读数，靠颜色表达状态）
    m_kevSlider.setBarColor(m_overloading ? TEXT_DANGER : SLIDER_BAR);
}

void ReactorParamsInstrument::render(sf::RenderWindow& window) {
    m_h2oSlider.render(window, m_h2oVal, 0.f, m_h2oRaw_kg, "kg");
    m_deutSlider.render(window, m_deutVal, 0.f, m_deutRaw_kg, "kg");
    m_waterFlow.render(window, m_waterFlow_kgs, "kg/s");
    m_deutFlow.render(window, m_deutFlow_kgs, "kg/s");
    m_massFlow.render(window, m_massFlow_kgs, "kg/s");
    m_power.render(window, m_power_W, "W", outputFormat::Style::Prefix);
    m_pressure.render(window, m_pressure_Pa, "Pa", outputFormat::Style::Prefix);
    m_kevSlider.render(window, m_tempKeV);   // 线性条，无值文本，过载色在 bind 中已设
}

// ============================================================
// AmmoPanel
// ============================================================

AmmoPanel::AmmoPanel(float x, float y) : m_x(x), m_y(y) {}

void AmmoPanel::addRow(const char* label, float ammo, float cap, bool alive) {
    auto row = std::make_unique<Row>();
    row->name.setText(label);
    // 数值显示区：标准后缀法(Prefix)显示无单位剩余整数 + 存活标记
    std::string v = outputFormat::numFormat(ammo, "", outputFormat::Style::Prefix);
    if (!alive) v += " DOWN";
    row->value.setText(v.c_str());
    row->value.setColor(alive ? TEXT_NORMAL : TEXT_DANGER);
    // 迷你填充条：0..capacity，衬底半透明，无指示三角
    row->bar = std::make_unique<slider>(0.f, cap, 0.f, m_barW, m_barH, "", "", "", 0,
                                        false, SLIDER_BAR, SLIDER_BACKING);
    row->ammoVal = ammo;
    m_rows.push_back(std::move(row));
}

void AmmoPanel::bind(const TelemetrySnapshot& snap) {
    m_rows.clear();   // 每帧按快照重建：行数随舰艇（炮塔/CIWS/弹型数）自动适配

    int mgIdx = 0, ciIdx = 0;
    for (const auto& g : snap.mainGuns) {
        char lab[16];
        if (g.slots.empty()) { addRow("MG", 0.f, 0.f, g.alive); continue; }
        for (int i = 0; i < (int)g.slots.size(); ++i) {
            snprintf(lab, sizeof(lab), "MG%d", mgIdx + 1);
            const auto& s = g.slots[i];
            addRow(lab, s.ammo, s.capacity, g.alive);
            mgIdx++;
        }
    }
    for (const auto& c : snap.ciwsGuns) {
        char lab[16];
        if (c.slots.empty()) { addRow("CIWS", 0.f, 0.f, c.alive); continue; }
        for (int i = 0; i < (int)c.slots.size(); ++i) {
            snprintf(lab, sizeof(lab), "CIWS%d", ciIdx + 1);
            const auto& s = c.slots[i];
            addRow(lab, s.ammo, s.capacity, c.alive);
            ciIdx++;
        }
    }
    for (const auto& m : snap.missiles) {
        addRow(m.name && m.name[0] ? m.name : "MISSILE",
               (float)m.count, (float)m.capacity, true);
    }

    // 位移排布：每行自顶向下
    float y = m_y;
    for (auto& r : m_rows) {
        r->name.setPosition(sf::Vector2f(m_x, y));                          // 标题：血条起点左侧
        r->bar->setPosition(sf::Vector2f(m_x + 145.f, y + 2.f));            // 血条
        r->value.setPosition(sf::Vector2f(m_x + 145.f + m_barW + 8.f, y));  // 数值：血条尾端右侧
        y += m_dy;
    }
}

void AmmoPanel::render(sf::RenderWindow& window) {
    for (const auto& r : m_rows) {
        r->name.draw(window);
        r->value.draw(window);
        if (r->bar) r->bar->render(window, r->ammoVal);
    }
}

// ============================================================
// SliderBankInstrument
// ============================================================

SliderBankInstrument::SliderBankInstrument()
    : m_pwrSlider(25.f, 400.f, 100.f, SLIDER_BAR_W, SLIDER_BAR_H, "PWR", "400%", "25%", 0,
                  true, SLIDER_BAR, SLIDER_BACKING, SLIDER_PENDING)
    , m_abSlider(0.f, 100.f, 0.f, SLIDER_BAR_W, SLIDER_BAR_H, "AB", "100%", "0%", 0,
                 true, SLIDER_BAR, SLIDER_BACKING, SLIDER_PENDING)
    , m_accelSlider(0.f, 10.f, 0.f, SLIDER_BAR_W, SLIDER_BAR_H, "ACEL", "10g", "0g", 0,
                    false, SLIDER_BAR, SLIDER_BACKING)
{
    // 手动排布：左下角纵向堆叠（可微调位置）
    m_pwrSlider.setPosition(sf::Vector2f(SLIDER_X0, SLIDER_PWR_Y));
    m_abSlider.setPosition(sf::Vector2f(SLIDER_X0, SLIDER_AB_Y));
    m_accelSlider.setPosition(sf::Vector2f(SLIDER_X0, SLIDER_ACEL_Y));
}

void SliderBankInstrument::bind(const TelemetrySnapshot& snap) {
    m_pwrVal   = snap.throttle * 100.f;
    m_abVal    = snap.afterburner * 100.f;
    m_accelVal = snap.accel_gees;
}

void SliderBankInstrument::render(sf::RenderWindow& window) {
    m_pwrSlider.render(window, m_pwrVal);                                  // 无量纲，旧逻辑
    m_abSlider.render(window, m_abVal);                                    // 无量纲，旧逻辑
    m_accelSlider.render(window, m_accelVal, 0.f, m_accelVal, "g");        // 有量纲：加速度 g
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
    // 左上角：消耗品 + 反应堆参数（固定布局）
    m_reactorParams = std::make_unique<ReactorParamsInstrument>(LEFT_READOUT_X, LEFT_READOUT_Y0);
    m_leftPanel.instruments().push_back(std::move(m_reactorParams));

    // 左下角：玩家控制运动学（加速度/加力/引擎功率）
    m_sliderBank = std::make_unique<SliderBankInstrument>();
    m_sliderPanel.instruments().push_back(std::move(m_sliderBank));

    // 右上角：弹药面板（动态）+ 反应堆控制按钮
    m_ammoPanel      = std::make_unique<AmmoPanel>(RIGHT_PANEL_X, RIGHT_PANEL_Y0);
    m_reactorButtons = std::make_unique<ReactorButtonControl>(BTN_X0, BTN_ROW_Y);
    m_rightPanel.instruments().push_back(std::move(m_ammoPanel));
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
