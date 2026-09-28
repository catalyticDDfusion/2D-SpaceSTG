#include "Ui.h"
#include "layout/DefaultLayout.h"
#include "Utility.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>

using namespace HUDLayout;

// ============================================================
// ReactorKinematicsPanel（左上角：反应堆 / 运动学 两栏位）
// ============================================================

ReactorKinematicsPanel::ReactorKinematicsPanel(float tabX, float topY)
    : m_share(0.f, 0.f)
    , m_pressure(0.f, 0.f)
    , m_deutFlow(-3, 0, SLIDER_BAR_W, LOGBAR_H, "fDEUT", false, SLIDER_BAR, SLIDER_BACKING)
    , m_temp(0.f, 40.f, 0.f, SLIDER_BAR_W, SLIDER_BAR_H, "TEMP", "40", "0", 0,
             false, SLIDER_BAR, SLIDER_BACKING)
    , m_h2o(0.f, 100.f, 0.f, SLIDER_BAR_W, SLIDER_BAR_H, "H2O", "100%", "0%", 0,
            false, SLIDER_BAR, SLIDER_BACKING)
    , m_deut(0.f, 100.f, 100.f, SLIDER_BAR_W, SLIDER_BAR_H, "DEUT", "100%", "0%", 0,
             false, SLIDER_BAR, SLIDER_BACKING)
    , m_veBar(3, 7, SLIDER_BAR_W, LOGBAR_H, "Ve", false, SLIDER_BAR, SLIDER_BACKING)
    , m_waterFlow(-1, 3, SLIDER_BAR_W, LOGBAR_H, "fH2O", false, SLIDER_BAR, SLIDER_BACKING)
    , m_flow(-3, 3, SLIDER_BAR_W, LOGBAR_H, "flow", false, SLIDER_BAR, SLIDER_BACKING)
    , m_tabX(tabX), m_topY(topY)
{
    // 核反应贡献比例：传【原始功率 W】，归一化由图表自己做 ⇒ 单位写 "%"
    // ★堆叠面积 ⇒ 三色不透明（半透明会互相透出）
    m_share.addSeries([](const TelemetrySnapshot& s) { return s.fusionPowerDD_W; },
                      sf::Color(255, 170, 60), "DD", "%");
    m_share.addSeries([](const TelemetrySnapshot& s) { return s.fusionPowerDT_W; },
                      sf::Color(90, 220, 140), "DT", "%");
    m_share.addSeries([](const TelemetrySnapshot& s) { return s.fusionPowerDHe3_W; },
                      sf::Color(200, 140, 255), "D3He", "%");

    // 压强：值/单位都传【基单位】（numFormat 自带 SI 前缀）
    m_pressure.addSeries(
        [](const TelemetrySnapshot& s) { return s.reactorPressure_MPa * 1e6f; },
        sf::Color(120, 200, 255), "PRES", "Pa");

    m_tabText.setCharacterSize(SliderText::LABEL_SIZE);   // 与滑动条标签同字号
    m_numLabel.setCharacterSize(18);
    m_numValue.setCharacterSize(18);
}

void ReactorKinematicsPanel::bind(const TelemetrySnapshot& snap) {
    // 图表每帧 bind（采样节拍在基类）—— 不因未显示而漏采历史
    m_share.bind(snap);
    m_pressure.bind(snap);

    m_h2oVal  = (snap.maxPropellant_kg > 0.001f)
              ? (snap.propellant_kg / snap.maxPropellant_kg * 100.f) : 0.f;
    m_deutVal = (snap.maxFusionFuel_kg > 0.001f)
              ? (snap.fusionFuel_kg / snap.maxFusionFuel_kg * 100.f) : 0.f;
    m_h2oKg   = snap.propellant_kg;
    m_deutKg  = snap.fusionFuel_kg;

    m_waterFlow_kgs = snap.waterFlow_kgs;
    m_deutFlow_kgs  = snap.deutFlow_kgs;
    m_flow_kgs      = snap.massFlow_kgs;
    m_ve            = snap.exhaustVel_mps;
    m_tempKeV       = snap.reactorTemp_keV;

    // 剩余燃烧时间 = min(水/水流率, 氘/氘流率)；某路流率为 0 ⇒ 该项视为∞（不构成限制）
    const float tWater = (snap.waterFlow_kgs > 1e-6f)
                       ? (snap.propellant_kg / snap.waterFlow_kgs)
                       : std::numeric_limits<float>::infinity();
    const float tDeut  = (snap.deutFlow_kgs > 1e-6f)
                       ? (snap.fusionFuel_kg / snap.deutFlow_kgs)
                       : std::numeric_limits<float>::infinity();
    m_burnTime_s = std::min(tWater, tDeut);
    m_burnValid  = std::isfinite(m_burnTime_s);

    // Δv = Ve·ln(m0/mf)：以【先耗尽的工质】为界 —— 按当前两路流率烧到该时刻，
    //   两种工质都已消耗（先耗尽的那路恰好见底，另一路按自身流率消耗一部分）
    const float m0 = snap.totalMass_kg;
    const float consumed = std::isfinite(m_burnTime_s)
                         ? (snap.waterFlow_kgs + snap.deutFlow_kgs) * m_burnTime_s : 0.f;
    m_deltaVValid  = m_burnValid && (m0 > 0.f) && (m0 - consumed > 0.f);
    m_deltaV_mps   = m_deltaVValid
                   ? (snap.exhaustVel_mps * std::log(m0 / (m0 - consumed))) : 0.f;
}

ReactorKinematicsPanel::Tab ReactorKinematicsPanel::tabAt(const sf::Vector2f& mouse) const {
    if (sf::FloatRect({m_tabX, m_topY}, {RKP_TAB_W, RKP_TAB_H}).contains(mouse))
        return Tab::Reactor;
    if (sf::FloatRect({m_tabX, m_topY + RKP_TAB_DY}, {RKP_TAB_W, RKP_TAB_H}).contains(mouse))
        return Tab::Kinematics;
    return Tab::None;
}

bool ReactorKinematicsPanel::handleContentEvent(const sf::Event& event, sf::Vector2f mouse) {
    const Tab hit = tabAt(mouse);

    if (event.is<sf::Event::MouseMoved>()) {
        m_hover = hit;                       // 悬停时实时更新（移开 → None）
        return false;
    }
    if (const auto* mb = event.getIf<sf::Event::MouseButtonPressed>()) {
        if (mb->button == sf::Mouse::Button::Left && hit != Tab::None) {
            m_expanded = (m_expanded == hit) ? Tab::None : hit;  // 再点同一栏位 = 收起
            m_hover    = hit;                                    // 鼠标仍在其上
            return true;
        }
    }
    return false;
}

void ReactorKinematicsPanel::drawTab(sf::RenderWindow& window, Tab tab, float y) {
    // 无底色：栏位项就是一行文字，状态用文字颜色表达（常态暗 / 悬浮亮 / 展开高亮）
    sf::Color c = RKP_TAB_IDLE_TEXT;
    if (m_expanded == tab)   c = RKP_TAB_ACTIVE_TEXT;
    else if (m_hover == tab) c = RKP_TAB_HOVER_TEXT;

    m_tabText.setText(tab == Tab::Reactor ? "反应堆" : "运动学");
    m_tabText.setColor(c);
    m_tabText.setCentered({m_tabX + RKP_TAB_W * 0.5f, y + RKP_TAB_H * 0.5f});
    m_tabText.draw(window);
}

void ReactorKinematicsPanel::drawNumber(sf::RenderWindow& window, float y,
                                        const char* label, const std::string& value) {
    const float cy = y + RKP_NUM_ROW_H * 0.5f;
    m_numLabel.setText(label);
    m_numLabel.setColor(TEXT_NORMAL);
    m_numLabel.setLeftCentered({RKP_CONTENT_X, cy});
    m_numLabel.draw(window);

    m_numValue.setText(value);
    m_numValue.setColor(TEXT_NORMAL);
    m_numValue.setLeftCentered({RKP_CONTENT_X + RKP_NUM_LABEL_W, cy});
    m_numValue.draw(window);
}

float ReactorKinematicsPanel::contentHeight() const {
    const float tabsH = RKP_TAB_DY * 2.f;
    const Tab full    = m_expanded;
    const Tab preview = (m_expanded == Tab::None) ? m_hover : Tab::None;

    float h = tabsH;
    if (full == Tab::Reactor || preview == Tab::Reactor) {
        float c = m_share.contentHeight() + RKP_CHART_GAP + m_pressure.contentHeight()
                + ((full == Tab::Reactor) ? RKP_CHART_ROW_GAP : RKP_CHART_GAP);
        if (full == Tab::Reactor) c += 2.f * LEFT_READOUT_DY;   // + 氘流率 + 温度
        h = std::max(h, c);
    } else if (full == Tab::Kinematics || preview == Tab::Kinematics) {
        float c = (full == Tab::Kinematics)
                ? (6.f * LEFT_READOUT_DY + 2.f * RKP_NUM_ROW_H) // 6 条 + 时间/Δv 两行
                : LEFT_READOUT_DY;                              // 预览：仅剩余水
        h = std::max(h, c);
    }
    return h;
}

void ReactorKinematicsPanel::render(sf::RenderWindow& window) {
    // 栏位项（左列）—— 先画，内容随后叠在右侧
    drawTab(window, Tab::Reactor, m_topY);
    drawTab(window, Tab::Kinematics, m_topY + RKP_TAB_DY);

    const Tab full    = m_expanded;
    const Tab preview = (m_expanded == Tab::None) ? m_hover : Tab::None;
    const float cx = RKP_CONTENT_X;
    float y = m_topY;

    if (full == Tab::Reactor || preview == Tab::Reactor) {
        // 悬浮预览 = 两张图（上下）；展开 = 再追氘流率 + 温度
        m_share.setPosition(cx, y);
        m_share.render(window);
        y += m_share.contentHeight() + RKP_CHART_GAP;   // 图 → 图：小间隙
        m_pressure.setPosition(cx, y);
        m_pressure.render(window);
        // 图 → 滑条行：滑条标签浮在条上方，必须另留间隔（否则标签压图的图例）
        y += m_pressure.contentHeight()
           + ((full == Tab::Reactor) ? RKP_CHART_ROW_GAP : RKP_CHART_GAP);
        if (full == Tab::Reactor) {
            m_deutFlow.setPosition(sf::Vector2f(cx, y));
            m_deutFlow.render(window, m_deutFlow_kgs, "kg/s");
            y += LEFT_READOUT_DY;
            m_temp.setPosition(sf::Vector2f(cx, y));
            m_temp.render(window, m_tempKeV, 0.f, m_tempKeV, "keV");
        }
    } else if (full == Tab::Kinematics || preview == Tab::Kinematics) {
        // 悬浮预览 = 仅剩余水；展开 = 全部参数 + 时间/Δv 两行纯数字
        m_h2o.setPosition(sf::Vector2f(cx, y));
        m_h2o.render(window, m_h2oVal, 0.f, m_h2oKg, "kg");
        y += LEFT_READOUT_DY;
        if (full == Tab::Kinematics) {
            m_deut.setPosition(sf::Vector2f(cx, y));
            m_deut.render(window, m_deutVal, 0.f, m_deutKg, "kg");
            y += LEFT_READOUT_DY;
            m_veBar.setPosition(sf::Vector2f(cx, y));
            m_veBar.render(window, m_ve, "m/s", outputFormat::Style::Prefix);
            y += LEFT_READOUT_DY;
            m_waterFlow.setPosition(sf::Vector2f(cx, y));
            m_waterFlow.render(window, m_waterFlow_kgs, "kg/s");
            y += LEFT_READOUT_DY;
            m_deutFlow.setPosition(sf::Vector2f(cx, y));
            m_deutFlow.render(window, m_deutFlow_kgs, "kg/s");
            y += LEFT_READOUT_DY;
            m_flow.setPosition(sf::Vector2f(cx, y));
            m_flow.render(window, m_flow_kgs, "kg/s");
            y += LEFT_READOUT_DY;
            drawNumber(window, y, "TIME",
                       m_burnValid
                           ? outputFormat::numFormat(m_burnTime_s, "s", outputFormat::Style::Prefix)
                           : std::string("--"));
            y += RKP_NUM_ROW_H;
            drawNumber(window, y, "dV",
                       m_deltaVValid
                           ? outputFormat::numFormat(m_deltaV_mps, "m/s", outputFormat::Style::Prefix)
                           : std::string("--"));
        }
    }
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
    m_reactorKinWin = std::make_unique<HudWindow>(sf::FloatRect());
    m_controlWin    = std::make_unique<HudWindow>(sf::FloatRect());
    m_weaponsWin    = std::make_unique<HudWindow>(sf::FloatRect());

    // 标题栏文字（信息组名，折叠后仍可见）
    m_reactorKinWin->setTitle("Reactor / Kinematics");
    m_controlWin->setTitle("Kinematics");
    m_weaponsWin->setTitle("Weapons");   // 默认展开（不调用 setCollapsed）

    // 左上：反应堆 / 运动学 合并栏位面板
    auto tabPanel = std::make_unique<ReactorKinematicsPanel>(RKP_TAB_X, RKP_TOP_Y);
    m_tabPanelObs = tabPanel.get();   // 观察指针：对象随后归 Panel 所有
    m_reactorKinWin->panel().instruments().push_back(std::move(tabPanel));
    // 栏位悬浮/点击靠窗口内容事件转发（HudWindow 不收 CommandQueue；栏位是纯内部状态）
    m_reactorKinWin->setContentEventSink(
        [this](const sf::Event& e, sf::Vector2f p) {
            return m_tabPanelObs && m_tabPanelObs->handleContentEvent(e, p);
        });

    // 左下：运动学滑条
    m_sliderBank = std::make_unique<SliderBankInstrument>();
    m_controlWin->panel().instruments().push_back(std::move(m_sliderBank));

    // 右上：弹药
    m_ammoPanel = std::make_unique<AmmoPanel>(AMMO_TOP_Y, 1);
    m_ammoObs   = m_ammoPanel.get();   // 观察指针：对象随后归 Panel 所有
    m_weaponsWin->panel().instruments().push_back(std::move(m_ammoPanel));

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
    m_reactorKinWin->update(deltaTime);
    m_controlWin->update(deltaTime);
    m_weaponsWin->update(deltaTime);

    m_reactorKinWin->panel().bind(snap);
    m_controlWin->panel().bind(snap);
    m_weaponsWin->panel().bind(snap);
    refreshWindowBases();   // 弹药行数/栏位状态可能变 → 窗口基区跟随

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
    m_reactorKinWin->render(window);
    m_controlWin->render(window);
    m_weaponsWin->render(window);
    m_reactorTelegraph->render(window);
    m_gunAmmoBtn.render(window);
    m_missileAmmoBtn.render(window);
    m_fpsText.draw(window);
}

void GameUI::layoutForWindow(const sf::RenderWindow& window) {
    m_winSize = window.getSize();
    m_reactorKinWin->panel().layoutForWindow(window);   // 内容自身布局（不变）
    m_controlWin->panel().layoutForWindow(window);
    m_weaponsWin->panel().layoutForWindow(window);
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

    // 左上：合并栏位面板（高度随栏位状态变化：悬浮预览 < 展开）
    const float rkpH = m_tabPanelObs ? m_tabPanelObs->contentHeight() : 0.f;
    m_reactorKinWin->setBase(sf::FloatRect(
        {HUD_WINDOW_PAD, RKP_TOP_Y - 40.f}, {RKP_WIN_W, rkpH + 40.f}));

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
    m_reactorKinWin->handleEvent(event, window);
    m_controlWin->handleEvent(event, window);
    m_weaponsWin->handleEvent(event, window);
}
