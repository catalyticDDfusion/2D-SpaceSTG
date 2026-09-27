#include "Ui.h"
#include "layout/DefaultLayout.h"
#include "Utility.h"
#include <algorithm>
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
    // 左侧锚定：m_x 贴左（距左缘 AMMO_LEFT_X），m_y 顶部固定。
    // 行位置由 bind() 每帧用 m_x 重排，此处仅更新 m_x 即可。
    (void)window;
    m_x = AMMO_LEFT_X;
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
// ReactorButtonControl 已由 ReactorTelegraphControl（车钟）取代，
// 实现见 ReactorTelegraph.h / ReactorTelegraph.cpp
// ============================================================

// ============================================================
// GameUI
// ============================================================

GameUI::GameUI() {
    // 三个可拖拽的半透明灰色信息框（只装只读信息）
    m_reactorWin = std::make_unique<HudWindow>(sf::FloatRect());
    m_controlWin = std::make_unique<HudWindow>(sf::FloatRect());
    m_weaponsWin = std::make_unique<HudWindow>(sf::FloatRect());
    m_chartWin = std::make_unique<HudWindow>(sf::FloatRect());
    m_shareWin = std::make_unique<HudWindow>(sf::FloatRect());

    // 标题栏文字（信息组名，折叠后仍可见）
    m_reactorWin->setTitle("Reactor");
    m_controlWin->setTitle("Kinematics");
    m_weaponsWin->setTitle("Weapons");   // 默认展开（不调用 setCollapsed）
    m_chartWin->setTitle("Reactor Pressure");
    m_shareWin->setTitle("Fusion Share");

    // 左上：反应堆/消耗品
    m_reactorParams = std::make_unique<ReactorParamsInstrument>(LEFT_READOUT_X, LEFT_READOUT_Y0);
    m_reactorWin->panel().instruments().push_back(std::move(m_reactorParams));

    // 左下：运动学滑条
    m_sliderBank = std::make_unique<SliderBankInstrument>();
    m_controlWin->panel().instruments().push_back(std::move(m_sliderBank));

    // 右上：弹药
    m_ammoPanel = std::make_unique<AmmoPanel>(AMMO_TOP_Y, 1);
    m_ammoObs   = m_ammoPanel.get();   // 观察指针：对象随后归 Panel 所有
    m_weaponsWin->panel().instruments().push_back(std::move(m_ammoPanel));

    // 左侧第二块：反应堆压强折线图（新组件验收）
    // ★ 只放【一类数值】：同图共用一套量程 → 不同量纲必须各开一张图。
    // ★ 值/单位都传【基单位】：numFormat 自带 SI 前缀，传 "MPa" 会叠成 "2.1MMPa"。
    auto chart = std::make_unique<LineChart>(LEFT_READOUT_X, CHART_WIN_Y);
    chart->addSeries([](const TelemetrySnapshot& s) { return s.reactorPressure_MPa * 1e6f; },
                     sf::Color(120, 200, 255), "PRES", "Pa");
    m_pressureObs = chart.get();
    m_chartWin->panel().instruments().push_back(std::move(chart));

    // 左侧第三块：聚变份额图。★ 传进去的是【原始功率 W】，归一化由图表自己做
    //   （见 PieShareChart::normalizeValues）⇒ 单位写 "%"，图例/刻度才印成百分比。
    //   ★ 堆叠面积 ⇒ 三色必须不透明，半透明会互相透出。
    auto share = std::make_unique<PieShareChart>(LEFT_READOUT_X, SHARE_WIN_Y);
    share->addSeries([](const TelemetrySnapshot& s) { return s.fusionPowerDD_W; },
                     sf::Color(255, 170,  60), "DD",   "%");
    share->addSeries([](const TelemetrySnapshot& s) { return s.fusionPowerDT_W; },
                     sf::Color( 90, 220, 140), "DT",   "%");
    share->addSeries([](const TelemetrySnapshot& s) { return s.fusionPowerDHe3_W; },
                     sf::Color(200, 140, 255), "D3He", "%");
    m_shareObs = share.get();
    m_shareWin->panel().instruments().push_back(std::move(share));

    // 反应堆车钟：右上角为圆心，交互控件，不进框（避免拖拽与点击冲突）
    m_reactorTelegraph = std::make_unique<ReactorTelegraphControl>();

    // 主炮弹种切换按钮（交互控件，同样不进框）：点一下切到下一个有弹的槽
    m_gunAmmoBtn.setSize(sf::Vector2f(AMMO_BTN_W, AMMO_BTN_H));
    m_gunAmmoBtn.setText("MG AMMO: --");
    m_gunAmmoBtn.setCallback([this] { m_cmdQueue.push(UICommandType::GunAmmoNext); });

    // 导弹选型切换按钮（交互控件）：点一下在对舰任务候选序上换下一个有弹的弹种
    m_missileAmmoBtn.setSize(sf::Vector2f(AMMO_BTN_W, AMMO_BTN_H));
    m_missileAmmoBtn.setText("MSL: --");
    m_missileAmmoBtn.setCallback([this] { m_cmdQueue.push(UICommandType::MissileAmmoNext); });

    m_fpsText.setText("FPS: --");   // 位置由 layoutForWindow 右下锚定
}

void GameUI::update(float deltaTime, const TelemetrySnapshot& snap) {
    // 先推进折叠动画，再绑定数据（折叠态不影响数据采集）
    m_reactorWin->update(deltaTime);
    m_controlWin->update(deltaTime);
    m_weaponsWin->update(deltaTime);
    m_chartWin->update(deltaTime);
    m_shareWin->update(deltaTime);

    m_reactorWin->panel().bind(snap);
    m_controlWin->panel().bind(snap);
    m_weaponsWin->panel().bind(snap);
    m_chartWin->panel().bind(snap);
    m_shareWin->panel().bind(snap);
    refreshWindowBases();   // 弹药行数可能变 → 窗口基区跟随

    // 车钟：读当前档位 + 推进游标动画（与矩形信息框互不干扰）
    m_reactorTelegraph->bind(snap);
    m_reactorTelegraph->update(deltaTime);

    // 主炮弹种按钮：标签跟随当前槽的弹种名
    refreshGunAmmoBtn(snap);
    refreshMissileAmmoBtn(snap);
}

// 按钮标签 = 首门主炮当前槽的弹种名（无主炮/无槽 → 占位）
// ★ 多门主炮时只显示首门 —— 切换是全舰统一的，故显示哪门都一样。
void GameUI::refreshGunAmmoBtn(const TelemetrySnapshot& snap) {
    const char* name = "--";
    if (!snap.mainGuns.empty()) {
        const auto& t = snap.mainGuns.front();
        const int i = t.currentSlot;
        if (i >= 0 && i < static_cast<int>(t.slots.size()) && t.slots[i].name && *t.slots[i].name)
            name = t.slots[i].name;
    }
    m_gunAmmoBtn.setText(std::string("MG AMMO: ") + name);
}

// 按钮标签 = 本帧对舰选型落到的弹种名（自动按优先级 / 手动按玩家选择，同一套挑选逻辑）
void GameUI::refreshMissileAmmoBtn(const TelemetrySnapshot& snap) {
    const char* name = "--";
    for (const auto& m : snap.missiles) {
        if (!m.selected) continue;
        if (m.name && *m.name) name = m.name;
        break;
    }
    m_missileAmmoBtn.setText(std::string("MSL: ") + name);
}

void GameUI::render(sf::RenderWindow& window) {
    m_reactorWin->render(window);
    m_controlWin->render(window);
    m_weaponsWin->render(window);
    m_chartWin->render(window);
    m_shareWin->render(window);
    m_reactorTelegraph->render(window);
    m_gunAmmoBtn.render(window);
    m_missileAmmoBtn.render(window);
    m_fpsText.draw(window);
}

void GameUI::layoutForWindow(const sf::RenderWindow& window) {
    m_winSize = window.getSize();
    m_reactorWin->panel().layoutForWindow(window);   // 内容自身布局（不变）
    m_controlWin->panel().layoutForWindow(window);
    m_weaponsWin->panel().layoutForWindow(window);
    m_chartWin->panel().layoutForWindow(window);
    m_shareWin->panel().layoutForWindow(window);
    m_reactorTelegraph->layoutForWindow(window);
    refreshWindowBases();
    // FPS 底部居中
    m_fpsText.setCentered(sf::Vector2f(
        static_cast<float>(m_winSize.x) * 0.5f,
        static_cast<float>(m_winSize.y) - FPS_BOTTOM_MARGIN));
}

// 各窗口内容基区（未拖动时的包围盒）——窗口只负责把它框起来
void GameUI::refreshWindowBases() {
    const float h = static_cast<float>(m_winSize.y);

    // 左上：反应堆面板（8 行堆叠）。base 左取 HUD_WINDOW_PAD → 框左紧贴窗口左缘(0)
    m_reactorWin->setBase(sf::FloatRect(
        {HUD_WINDOW_PAD, LEFT_READOUT_Y0 - 40.f},
        {SLIDER_BAR_W + 130.f, 7.f * LEFT_READOUT_DY + 70.f}));

    // 左下：滑条组（3 行，底锚定）。base 左同取 HUD_WINDOW_PAD → 框左贴 0
    const float bottom = h - SLIDER_BOTTOM_MARGIN;
    m_controlWin->setBase(sf::FloatRect(
        {HUD_WINDOW_PAD, bottom - 2.f * SLIDER_ROW_GAP - 40.f},
        {SLIDER_BAR_W + 130.f, 2.f * SLIDER_ROW_GAP + 70.f}));

    // 左侧：弹药（动态行数）
    const int rows = std::max(1, m_ammoObs ? m_ammoObs->rowCount() : 1);
    const float top = AMMO_TOP_Y - 40.f;
    const float bot = AMMO_TOP_Y + static_cast<float>(rows) * AMMO_ROW_GAP;
    m_weaponsWin->setBase(sf::FloatRect(
        {AMMO_LEFT_X - 80.f, top}, {AMMO_BAR_W + 200.f, bot - top}));

    // 主炮弹种按钮：贴在同一块基区的下缘（弹药行数变了跟着走）
    const float btnX = AMMO_LEFT_X - 80.f;
    const float btnY = bot + AMMO_BTN_GAP;
    m_gunAmmoBtn.setPosition(sf::Vector2f(btnX, btnY));
    m_missileAmmoBtn.setPosition(sf::Vector2f(btnX, btnY + AMMO_BTN_H + AMMO_BTN_GAP));

    // 左侧第二块：压强折线图（高度按内容算：图框 + 图例）
    const float chartH = m_pressureObs ? m_pressureObs->contentHeight() : 0.f;
    m_chartWin->setBase(sf::FloatRect(
        {HUD_WINDOW_PAD, CHART_WIN_Y}, {CHART_WIN_W, chartH + 40.f}));

    // 左侧第三块：份额图（高度同样按内容算：图框 + 3 行图例）
    const float shareH = m_shareObs ? m_shareObs->contentHeight() : 0.f;
    m_shareWin->setBase(sf::FloatRect(
        {HUD_WINDOW_PAD, SHARE_WIN_Y}, {CHART_WIN_W, shareH + 40.f}));
}

void GameUI::setFPS(float fps) {
    char buf[16];
    snprintf(buf, sizeof(buf), "FPS: %d", static_cast<int>(fps));
    m_fpsText.setText(buf);
}

void GameUI::handleEvent(const sf::Event& event, const sf::RenderWindow& window) {
    m_reactorTelegraph->handleEvent(event, window, m_cmdQueue);
    m_gunAmmoBtn.handleEvent(event, window);   // 点击 → 回调自身推 GunAmmoNext
    m_missileAmmoBtn.handleEvent(event, window);
    m_reactorWin->handleEvent(event, window);
    m_controlWin->handleEvent(event, window);
    m_weaponsWin->handleEvent(event, window);
    m_chartWin->handleEvent(event, window);
    m_shareWin->handleEvent(event, window);
}
