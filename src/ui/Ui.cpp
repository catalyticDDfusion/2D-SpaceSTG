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
    , m_waterFlow(-1, 3, SLIDER_BAR_W, LOGBAR_H, "fH2O", false, SLIDER_BAR, SLIDER_BACKING)
    , m_deutFlow(-3, 0, SLIDER_BAR_W, LOGBAR_H, "fDEUT",  false, SLIDER_BAR, SLIDER_BACKING)
    , m_massFlow(-3, 3, SLIDER_BAR_W, LOGBAR_H, "flow",  false, SLIDER_BAR, SLIDER_BACKING)
    , m_power(6, 14, SLIDER_BAR_W, LOGBAR_H, "PWR",    false, SLIDER_BAR, SLIDER_BACKING)
    , m_pressure(5, 9, SLIDER_BAR_W, LOGBAR_H, "PRES", false, SLIDER_BAR, SLIDER_BACKING)
    , m_kevSlider(0.f, 40.f, 0.f, SLIDER_BAR_W, SLIDER_BAR_H, "TEMP", "40", "0", 0,
                  false, SLIDER_BAR, SLIDER_BACKING)
    , m_exhaustVel_mps(3, 7, SLIDER_BAR_W, LOGBAR_H, "Ve", false, SLIDER_BAR, SLIDER_BACKING)

{
    // 左上角：自上而下位移排布（固定布局，不做动态适配）
    float yy = y;
    const float dx = x;
    m_h2oSlider.setPosition(sf::Vector2f(dx, yy));              yy += LEFT_READOUT_DY;
    m_deutSlider.setPosition(sf::Vector2f(dx, yy));             yy += LEFT_READOUT_DY;
    m_waterFlow.setPosition(sf::Vector2f(dx, yy));              yy += LEFT_READOUT_DY;
    m_deutFlow.setPosition(sf::Vector2f(dx, yy));               yy += LEFT_READOUT_DY;
    m_massFlow.setPosition(sf::Vector2f(dx, yy));               yy += LEFT_READOUT_DY;
    m_power.setPosition(sf::Vector2f(dx, yy));                  yy += LEFT_READOUT_DY;
    m_pressure.setPosition(sf::Vector2f(dx, yy));               yy += LEFT_READOUT_DY;
    m_kevSlider.setPosition(sf::Vector2f(dx, yy));              yy += LEFT_READOUT_DY;
    m_exhaustVel_mps.setPosition(sf::Vector2f(dx, yy));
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
    m_exhaustVel = snap.exhaustVel_mps;
}

void ReactorParamsInstrument::render(sf::RenderWindow& window) {
    m_h2oSlider.render(window, m_h2oVal, 0.f, m_h2oRaw_kg, "kg");
    m_deutSlider.render(window, m_deutVal, 0.f, m_deutRaw_kg, "kg");
    m_waterFlow.render(window, m_waterFlow_kgs, "kg/s");
    if(m_deutFlow_kgs < 1.0e-6)
        m_deutFlow.render(window, 0.f, "kg/s");
    else
    m_deutFlow.render(window, m_deutFlow_kgs, "kg/s");
    m_massFlow.render(window, m_massFlow_kgs, "kg/s");
    m_power.render(window, m_power_W, "W", outputFormat::Style::Prefix);
    m_pressure.render(window, m_pressure_Pa, "Pa", outputFormat::Style::Prefix);
    m_kevSlider.render(window, m_tempKeV, 0.f, m_tempKeV, "keV");
    m_exhaustVel_mps.render(window, m_exhaustVel, "m/s", outputFormat::Style::Prefix);
}

// ============================================================
// AmmoPanel
// ============================================================

// 单帧行的原始数据（生成时一次性采集，结构稳定后不再重建）
struct AmmoRowData {
    std::string label;   // 标题："MG1" / "CIWS2" / 弹型名
    float ammo = 0.f;    // 当前余量
    float cap  = 0.f;    // 容量（上限）
    bool  alive = true;  // 存活标记（预留：未来变色接口，暂不使用）
};

AmmoPanel::AmmoPanel(float y, int type) : m_y(y), m_type(type) {}

void AmmoPanel::addRow(const char* label, float ammo, float cap, bool alive) {
    auto row = std::make_unique<Row>();
    // 标题按原文字逻辑传入内置 label；上限=容量，下限=0
    std::string capStr = outputFormat::numFormat(cap, "", outputFormat::Style::Prefix);
    (void)alive;   // 预留：存活变色机制，未来在此按 alive 切 setBarColor(TEXT_DANGER)
    row->bar = std::make_unique<slider>(0.f, cap, 0.f, AMMO_BAR_W, AMMO_BAR_H,
                                        label, capStr, "0", m_type,
                                        false, SLIDER_BAR, SLIDER_BACKING);
    row->ammoVal = ammo;
    m_rows.push_back(std::move(row));
}

void AmmoPanel::bind(const TelemetrySnapshot& snap) {
    // 采集本帧全部行数据（数量 + 标签 + 余量 + 容量）
    std::vector<AmmoRowData> rows;
    rows.reserve(64);

    int mgIdx = 0, ciIdx = 0;
    for (const auto& g : snap.mainGuns) {
        char lab[16];
        if (g.slots.empty()) { rows.push_back({"MG", 0.f, 0.f, g.alive}); continue; }
        for (int i = 0; i < (int)g.slots.size(); ++i) {
            snprintf(lab, sizeof(lab), "MG%d", mgIdx + 1);
            const auto& s = g.slots[i];
            rows.push_back({lab, s.ammo, s.capacity, g.alive});
            mgIdx++;
        }
    }
    for (const auto& c : snap.ciwsGuns) {
        char lab[16];
        if (c.slots.empty()) { rows.push_back({"CIWS", 0.f, 0.f, c.alive}); continue; }
        for (int i = 0; i < (int)c.slots.size(); ++i) {
            snprintf(lab, sizeof(lab), "CIWS%d", ciIdx + 1);
            const auto& s = c.slots[i];
            rows.push_back({lab, s.ammo, s.capacity, c.alive});
            ciIdx++;
        }
    }
    for (const auto& m : snap.missiles) {
        rows.push_back({m.name && m.name[0] ? m.name : "MISSILE",
                        (float)m.count, (float)m.capacity, true});
    }

    // 结构（行数）变化才重建 slider —— 只有生成时动态；否则每帧仅刷新余量数值
    if (rows.size() != m_rows.size()) {
        m_rows.clear();
        for (const auto& rd : rows)
            addRow(rd.label.c_str(), rd.ammo, rd.cap, rd.alive);
    } else {
        for (size_t i = 0; i < m_rows.size(); ++i)
            m_rows[i]->ammoVal = rows[i].ammo;
    }

    // 位移排布：每行自顶向下（位置固定，重建时不需重算）
    float y = m_y;
    for (auto& r : m_rows) {
        r->bar->setPosition(sf::Vector2f(m_x, y));
        y += AMMO_ROW_GAP;
    }
}

void AmmoPanel::render(sf::RenderWindow& window) {
    for (const auto& r : m_rows)
        r->bar->render(window, r->ammoVal, 0.f, r->ammoVal, "");
}

void AmmoPanel::layoutForWindow(const sf::RenderWindow& window) {
    // 右上角锚定：m_x 贴右（距右缘 RIGHT_PANEL_MARGIN），m_y 顶部固定。
    // 行位置由 bind() 每帧用 m_x 重排，此处仅更新 m_x 即可。
    m_x = static_cast<float>(window.getSize().x) - RIGHT_PANEL_MARGIN;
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
    // 位置由 layoutForWindow 左下角锚定，构造不排布
}

void SliderBankInstrument::bind(const TelemetrySnapshot& snap) {
    m_pwrVal   = snap.throttle * 100.f;
    m_abVal    = snap.afterburner * 100.f;
    m_accelVal = snap.accel_gees;
    m_overloading   = snap.overloading;
    // 过载警示：血条转危险红（无数值读数，靠颜色表达状态）
    m_accelSlider.setBarColor(m_overloading ? TEXT_DANGER : SLIDER_BAR);
}

void SliderBankInstrument::render(sf::RenderWindow& window) {
    m_pwrSlider.render(window, m_pwrVal);                                  // 无量纲，旧逻辑
    m_abSlider.render(window, m_abVal);                                    // 无量纲，旧逻辑
    m_accelSlider.render(window, m_accelVal, 0.f, m_accelVal, "g");        // 有量纲：加速度 g
}

void SliderBankInstrument::layoutForWindow(const sf::RenderWindow& window) {
    // 左下角锚定：PWR 贴底（距下缘 SLIDER_BOTTOM_MARGIN），其余自下而上堆叠
    float bottom = static_cast<float>(window.getSize().y) - SLIDER_BOTTOM_MARGIN;
    m_pwrSlider.setPosition(sf::Vector2f(SLIDER_X0, bottom));
    m_abSlider.setPosition(sf::Vector2f(SLIDER_X0, bottom - SLIDER_ROW_GAP));
    m_accelSlider.setPosition(sf::Vector2f(SLIDER_X0, bottom - SLIDER_ROW_GAP * 2.f));
}

// ============================================================
// ReactorButtonControl
// ============================================================

ReactorButtonControl::ReactorButtonControl() {
    const float w = BTN_W;
    const float h = BTN_H;

    // 位置由 layoutForWindow 统一右锚定，构造只建样式与回调
    auto mkBtn = [&](Button& b, const char* label,
                     sf::Color hov, sf::Color prs) {
        b.setText(label);
        b.setSize(sf::Vector2f(w, h));
        b.setColors(BTN_IDLE, hov, prs);
    };

    mkBtn(m_btnStartup,  "STARTUP",  BTN_START_HOVER,  BTN_START_PRESS);
    mkBtn(m_btnStandby,  "STANDBY",  BTN_START_HOVER,  BTN_START_PRESS);
    mkBtn(m_btnCombat,   "COMBAT",   BTN_COMBAT_HOVER, BTN_COMBAT_PRESS);
    mkBtn(m_btnShutdown, "SHUTDOWN", BTN_DANGER_HOVER, BTN_DANGER_PRESS);
    mkBtn(m_btnDepress,  "DEPRESS",  BTN_DANGER_HOVER, BTN_DANGER_PRESS);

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

void ReactorButtonControl::layoutForWindow(const sf::RenderWindow& window) {
    // 右上角锚定：整组右缘贴右（距右缘 BTN_RIGHT_MARGIN），y 顶部固定
    float x0 = static_cast<float>(window.getSize().x) - BTN_GROUP_W - BTN_RIGHT_MARGIN;
    const float y = BTN_ROW_Y;
    m_btnStartup.setPosition(sf::Vector2f(x0, y));
    m_btnStandby.setPosition(sf::Vector2f(x0 + (BTN_W + BTN_GAP), y));
    m_btnCombat.setPosition(sf::Vector2f(x0 + (BTN_W + BTN_GAP) * 2.f, y));
    m_btnShutdown.setPosition(sf::Vector2f(x0 + (BTN_W + BTN_GAP) * 3.f, y));
    m_btnDepress.setPosition(sf::Vector2f(x0 + (BTN_W + BTN_GAP) * 4.f, y));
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

    // 右上角：弹药面板（动态）+ 反应堆控制按钮（位置由 layoutForWindow 锚定）
    m_ammoPanel      = std::make_unique<AmmoPanel>(RIGHT_PANEL_Y0, 1);   // 弹药条（右锚定）
    m_reactorButtons = std::make_unique<ReactorButtonControl>();
    m_rightPanel.instruments().push_back(std::move(m_ammoPanel));
    m_rightPanel.controls().push_back(std::move(m_reactorButtons));

    m_fpsText.setText("FPS: --");   // 位置由 layoutForWindow 右下锚定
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

void GameUI::layoutForWindow(const sf::RenderWindow& window) {
    m_leftPanel.layoutForWindow(window);    // 左上角（绝对偏移，内部 no-op）
    m_sliderPanel.layoutForWindow(window);  // 左下角滑条组
    m_rightPanel.layoutForWindow(window);   // 右上角弹药 + 反应堆按钮
    // FPS 右下角锚定
    sf::Vector2u ws = window.getSize();
    m_fpsText.setPosition(sf::Vector2f(
        static_cast<float>(ws.x) - FPS_RIGHT_MARGIN,
        static_cast<float>(ws.y) - FPS_BOTTOM_MARGIN));
}

void GameUI::setFPS(float fps) {
    char buf[16];
    snprintf(buf, sizeof(buf), "FPS: %d", static_cast<int>(fps));
    m_fpsText.setText(buf);
}

void GameUI::handleEvent(const sf::Event& event, const sf::RenderWindow& window) {
    m_rightPanel.handleEvent(event, window, m_cmdQueue);
}
