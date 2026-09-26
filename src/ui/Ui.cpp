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
    layoutAt(x, y);   // 构造即排一次；此后由 GameUI 按左侧栏的堆叠位置每帧重排
}

// 自上而下位移排布（固定布局，不做动态适配）。
// ★ 位置必须每次重排：左侧栏上方的表单折叠/展开会改变本表单的基区 y。
void ReactorParamsInstrument::layoutAt(float x, float y) {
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

void AmmoPanel::layoutAt(float x, float y) {
    // 左侧栏堆叠：x/y 由 GameUI 给定。行位置由 bind() 每帧用 m_x 重排，此处更新锚点即可。
    m_x = x;
    m_y = y;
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

void SliderBankInstrument::layoutAt(float x, float y) {
    // 自上而下三行（左侧栏堆叠时由 GameUI 给定 x/y；原先是左下角锚定）
    m_pwrSlider.setPosition(sf::Vector2f(x, y));
    m_abSlider.setPosition(sf::Vector2f(x, y + SLIDER_ROW_GAP));
    m_accelSlider.setPosition(sf::Vector2f(x, y + SLIDER_ROW_GAP * 2.f));
}

// ============================================================
// ReactorButtonControl 已由 ReactorTelegraphControl（车钟）取代，
// 实现见 ReactorTelegraph.h / ReactorTelegraph.cpp
// ============================================================

// ============================================================
// GameUI
// ============================================================

GameUI::GameUI() {
    // ── 左侧栏：4 个可折叠表单（需求②：数据表单全部收纳到左侧）──
    // 每个表单 = 一个 HudWindow（自带折叠动画 / 标题栏 / 视口裁剪）。
    m_reactorWin = std::make_unique<HudWindow>(sf::FloatRect());
    m_propWin    = std::make_unique<HudWindow>(sf::FloatRect());
    m_motionWin  = std::make_unique<HudWindow>(sf::FloatRect());
    m_weaponsWin = std::make_unique<HudWindow>(sf::FloatRect());

    // 标题栏文字 —— 折叠态下"只剩一行文字按钮"，所以标题就是那个文字按钮
    m_reactorWin->setTitle("反应堆");
    m_propWin->setTitle("推进");
    m_motionWin->setTitle("运动");
    m_weaponsWin->setTitle("武器");
    // 默认：反应堆【展开】（按指示默认显示），其余折叠；点标题栏切换（见 HudWindow::handleEvent）
    m_reactorWin->setCollapsed(false);
    m_propWin->setCollapsed(true);
    m_motionWin->setCollapsed(true);
    m_weaponsWin->setCollapsed(true);

    // ── 四个表单的内容：按指示【只保留动态图表】（曲线窗口 10 s，见 ChartLayout）──
    // 原先各表单还挂着仪表/滑条组/弹药面板，现全部撤掉：主屏的主要参数已由
    // 左下两条竖直状况条 + 右下武器框承担（见 StatusBarLayout / WeaponSelectBox）。
    {
        auto ch = std::make_unique<Chart>(LeftColumn::X, 0.f);
        ch->addSeries([](const TelemetrySnapshot& s) { return s.reactorTemp_keV; },
                      ChartLayout::C_TEMP, "温度", "keV");
        ch->addSeries([](const TelemetrySnapshot& s) { return s.reactorPressure_MPa; },
                      ChartLayout::C_PRES, "压强", "MPa");
        ch->addSeries([](const TelemetrySnapshot& s) { return s.fusionPower_MW; },
                      ChartLayout::C_PWR, "功率", "MW");
        m_reactorChart = ch.get();
        m_reactorWin->panel().instruments().push_back(std::move(ch));
    }

    {
        auto ch = std::make_unique<Chart>(LeftColumn::X, 0.f);
        ch->addSeries([](const TelemetrySnapshot& s) { return s.thrust_N; },
                      ChartLayout::C_THRUST, "推力", "N");
        ch->addSeries([](const TelemetrySnapshot& s) { return s.throttle; },
                      ChartLayout::C_THROTTLE, "油门", "");
        ch->addSeries([](const TelemetrySnapshot& s) { return s.afterburner; },
                      ChartLayout::C_AB, "加力", "");
        ch->addSeries([](const TelemetrySnapshot& s) { return s.massFlow_kgs; },
                      ChartLayout::C_FLOW, "流率", "kg/s");
        m_propChart = ch.get();
        m_propWin->panel().instruments().push_back(std::move(ch));
    }

    {
        auto ch = std::make_unique<Chart>(LeftColumn::X, 0.f);
        ch->addSeries([](const TelemetrySnapshot& s) { return s.speed_mps; },
                      ChartLayout::C_SPEED, "速度", "m/s");
        ch->addSeries([](const TelemetrySnapshot& s) { return s.accel_gees; },
                      ChartLayout::C_ACCEL, "加速度", "g");
        m_motionChart = ch.get();
        m_motionWin->panel().instruments().push_back(std::move(ch));
    }

    {
        // 武器表单原先没有曲线（只有弹药面板）→ 按"四个表单都一样"补一条：
        // 主炮弹药合计 + 导弹余量合计（由快照就地求和，不新增遥测字段）。
        // 价值：一条随时间单调下降的台阶线 = 弹药消耗史。
        auto ch = std::make_unique<Chart>(LeftColumn::X, 0.f);
        ch->addSeries([](const TelemetrySnapshot& s) {
                          float sum = 0.f;
                          for (const auto& t : s.mainGuns)
                              for (const auto& sl : t.slots) sum += sl.ammo;
                          return sum;
                      }, ChartLayout::C_AMMO, "弹药", "发");
        ch->addSeries([](const TelemetrySnapshot& s) {
                          float sum = 0.f;
                          for (const auto& m : s.missiles) sum += static_cast<float>(m.count);
                          return sum;
                      }, ChartLayout::C_MISSILE, "导弹", "枚");
        m_weaponsChart = ch.get();
        m_weaponsWin->panel().instruments().push_back(std::move(ch));
    }

    // 反应堆车钟：右上角为圆心，交互控件，不进框（避免拖拽与点击冲突）
    m_reactorTelegraph = std::make_unique<ReactorTelegraphControl>();

    // 右下：武器选择框（交互控件，同样不进框）：点哪一行就选中哪一行
    m_weaponBox = std::make_unique<WeaponSelectBox>();

    m_fpsText.setText("FPS: --");   // 位置由 layoutForWindow 顶部居中

    // 准星旁读数：字号/配色固定，位置每帧跟随鼠标（故不参与 layoutForWindow）
    m_cursorGunLine.setCharacterSize(CURSOR_READOUT_FONT);
    m_cursorGunLine.setColor(CURSOR_READOUT_COLOR);
    m_cursorMissileLine.setCharacterSize(CURSOR_READOUT_FONT);
    m_cursorMissileLine.setColor(CURSOR_READOUT_COLOR);

    // ── 小地图两侧的竖直状况条（左 = 节流阀，右 = 反应堆）──
    // 配色/标签/字号只在构造时定一次；位置每帧由 layoutGauges 依窗口尺寸算。
    m_throttleGauge.fillColor = StatusBarLayout::BAR_FILL_THROTTLE;
    m_throttleGauge.label.setText("节流阀");
    m_reactorGauge.fillColor = StatusBarLayout::BAR_FILL_REACTOR;
    m_reactorGauge.label.setText("反应堆");
    for (VertGauge *g : {&m_throttleGauge, &m_reactorGauge}) {
        g->bg.setFillColor(StatusBarLayout::BAR_BG);
        g->label.setCharacterSize(StatusBarLayout::LABEL_FONT);
        g->label.setColor(StatusBarLayout::LABEL);
    }
}

void GameUI::update(float deltaTime, const TelemetrySnapshot& snap) {
    // 先推进折叠动画，再绑定数据（折叠态不影响数据采集）
    m_reactorWin->update(deltaTime);
    m_propWin->update(deltaTime);
    m_motionWin->update(deltaTime);
    m_weaponsWin->update(deltaTime);

    m_reactorWin->panel().bind(snap);
    m_propWin->panel().bind(snap);
    m_motionWin->panel().bind(snap);
    m_weaponsWin->panel().bind(snap);
    refreshWindowBases();   // 折叠动画 / 弹药行数都可能变 → 左栏每帧重排

    // 车钟：读当前档位（原游标弹簧动画随"箭头 + 中文读数"改造一并移除）
    m_reactorTelegraph->bind(snap);

    // 右下武器框：重建行表（行数变化时自动重排）
    m_weaponBox->bind(snap);

    // ── 准星旁读数（草图：指针附近显示当前弹种与余量）──
    // ★ 与武器框同源（都读 snapshot），不额外缓存状态：每帧重算，改口径只需改一处数据源。
    char buf[64];
    m_cursorGunLine.setText("");
    if (!snap.mainGuns.empty()) {
        const auto& t = snap.mainGuns.front();   // 与武器框同口径：只取首门主炮
        if (t.currentSlot >= 0 && t.currentSlot < static_cast<int>(t.slots.size())) {
            const auto& s = t.slots[static_cast<std::size_t>(t.currentSlot)];
            const int pct = s.capacity > 0.f
                                ? static_cast<int>(s.ammo / s.capacity * 100.f) : 0;
            std::snprintf(buf, sizeof(buf), "%s %d%%",
                          (s.name && *s.name) ? s.name : "?", pct);
            m_cursorGunLine.setText(buf);
        }
    }

    m_cursorMissileLine.setText("");
    for (const auto& m : snap.missiles) {
        if (!m.selected) continue;               // 只显示"本帧选中的那一型"
        std::snprintf(buf, sizeof(buf), "%s %dr",
                      (m.name && *m.name) ? m.name : "?", m.count);
        m_cursorMissileLine.setText(buf);
        break;
    }

    // ── 竖直状况条：节流阀开度 / 反应堆温度 ──
    // 与左栏同源（都读 snapshot），不额外缓存状态；夹紧到 0..1 使条不越界。
    m_throttleGauge.frac = std::min(snap.throttle, 1.f);   // >1 = 过载
    m_reactorGauge.frac  = std::clamp(
        snap.reactorTemp_keV / StatusBarLayout::REACTOR_TEMP_MAX_KEV, 0.f, 1.f);
}

void GameUI::render(sf::RenderWindow& window) {
    m_reactorWin->render(window);
    m_propWin->render(window);
    m_motionWin->render(window);
    m_weaponsWin->render(window);
    m_reactorTelegraph->render(window);
    m_weaponBox->render(window);
    m_fpsText.draw(window);

    // 准星旁读数：贴着鼠标画（UI 视图是 1:1 窗口像素空间，故鼠标像素可直接当坐标）
    const sf::Vector2i mp = sf::Mouse::getPosition(window);
    const float rx = static_cast<float>(mp.x) + CURSOR_READOUT_DX;
    const float ry = static_cast<float>(mp.y) + CURSOR_READOUT_DY;
    m_cursorGunLine.setLeftCentered({rx, ry});
    m_cursorGunLine.draw(window);
    m_cursorMissileLine.setLeftCentered({rx, ry + CURSOR_READOUT_LINE_H});
    m_cursorMissileLine.draw(window);

    // 小地图两侧的竖直状况条（在信息窗之后画，压在其它 UI 之上）
    drawGauge(window, m_throttleGauge);
    drawGauge(window, m_reactorGauge);
}

void GameUI::layoutForWindow(const sf::RenderWindow& window) {
    m_winSize = window.getSize();
    // 各表单内容由 stackLeftColumn 统一排布（Instrument 用绝对坐标，没有布局系统），
    // 故这里不再逐个调 panel().layoutForWindow。
    m_reactorTelegraph->layoutForWindow(window);
    m_weaponBox->layoutForWindow(window);
    refreshWindowBases();
    layoutGauges();   // 两根状况条贴在正下方小地图的左右两侧
    // ★ FPS 由底部正中挪到顶部正中：底部正中让给贴地小地图（见 MinimapLayout）。
    m_fpsText.setCentered(sf::Vector2f(
        static_cast<float>(m_winSize.x) * 0.5f,
        FPS_TOP_Y));
}

// ============================================================
// 小地图两侧的竖直状况条
// ============================================================

void GameUI::layoutGauges() {
    // ★ 几何全部由 MinimapLayout 推出（同一数据源），故窗口尺寸变化时
    //   "条 / 圆 / 条"三者不会散架，也不会各算一套而错位。
    const float cx = static_cast<float>(m_winSize.x) * 0.5f;
    const float cy = static_cast<float>(m_winSize.y) -
                     MinimapLayout::BOTTOM_MARGIN - MinimapLayout::R;
    const float top    = cy - MinimapLayout::R + StatusBarLayout::TOP_INSET;
    const float height = 2.f * MinimapLayout::R
                         - StatusBarLayout::TOP_INSET - StatusBarLayout::BOTTOM_INSET;
    const float dx = MinimapLayout::R + StatusBarLayout::GAP;   // 圆心到条内缘

    m_throttleGauge.x = cx - dx - StatusBarLayout::W;   // 左
    m_reactorGauge.x  = cx + dx;                        // 右

    for (VertGauge *g : {&m_throttleGauge, &m_reactorGauge}) {
        g->top = top;
        g->h   = height;
        g->bg.setSize({StatusBarLayout::W, height});
        g->bg.setPosition({g->x, top});
        // 标签在条上方：条下已贴窗口下缘，没有放文字的空间
        g->label.setCentered({g->x + StatusBarLayout::W * 0.5f,
                              top - StatusBarLayout::LABEL_CENTER_DY});
    }
}

void GameUI::drawGauge(sf::RenderWindow &window, VertGauge &g) {
    window.draw(g.bg);
    const float fillH = g.h * g.frac;
    if (fillH > 0.f) {
        g.fill.setSize({StatusBarLayout::W, fillH});
        g.fill.setPosition({g.x, g.top + (g.h - fillH)});   // 自底部往上长
        g.fill.setFillColor(g.fillColor);
        window.draw(g.fill);
    }
    g.label.draw(window);
}

// 窗口基区重算 = 左侧栏重排（两个名字同义，保留旧名以免调用点到处改）
void GameUI::refreshWindowBases() {
    stackLeftColumn();
}

// ============================================================
// stackLeftColumn — 左侧栏：4 个表单自上而下堆叠，并排布各自内容
// ============================================================
// ★ 按每个窗口的【当前动画高度】(frameHeight) 推进 y，而不是按内容高度 ——
//   于是折叠/展开的过程中，后面的条目会平滑跟随（动画由 HudWindow::update 推进）。
// ★ 内容必须【每帧】重排：上方表单的高度一变，下方表单的基区 y 就跟着变，
//   而 Instrument 用的是绝对坐标（本仓库没有布局系统），只能在这里统一重排。

void GameUI::stackLeftColumn() {
    float y = 0.f;

    // 放一个表单：让它的【框顶】落在当前 y，返回其内容基区的顶 y。
    // 框 = 基区上扩 HUD_WINDOW_PAD、再上抬 HUD_TITLE_H，故基区 y 要把这两项加回去。
    auto place = [&](HudWindow& w, float contentH) -> float {
        const float baseY = y + HUD_WINDOW_PAD + HUD_TITLE_H;
        w.setBase(sf::FloatRect({LeftColumn::X, baseY}, {LeftColumn::W, contentH}));
        y += w.frameHeight() + LeftColumn::GAP;   // 用动画高度，折叠时后方条目上移
        return baseY;
    };

    // ── 四个表单的内容都只有曲线+图例，故高度取各自的 contentHeight()（含图例，随曲线数变）──
    const float reactorY = place(*m_reactorWin, m_reactorChart->contentHeight());
    if (m_reactorChart) m_reactorChart->setPosition(LeftColumn::X, reactorY);

    const float propY = place(*m_propWin, m_propChart->contentHeight());
    if (m_propChart) m_propChart->setPosition(LeftColumn::X, propY);

    const float motionY = place(*m_motionWin, m_motionChart->contentHeight());
    if (m_motionChart) m_motionChart->setPosition(LeftColumn::X, motionY);

    const float weaponsY = place(*m_weaponsWin, m_weaponsChart->contentHeight());
    if (m_weaponsChart) m_weaponsChart->setPosition(LeftColumn::X, weaponsY);
}

void GameUI::setFPS(float fps) {
    char buf[16];
    snprintf(buf, sizeof(buf), "FPS: %d", static_cast<int>(fps));
    m_fpsText.setText(buf);
}

void GameUI::handleEvent(const sf::Event& event, const sf::RenderWindow& window) {
    m_reactorTelegraph->handleEvent(event, window, m_cmdQueue);
    m_weaponBox->handleEvent(event, window, m_cmdQueue);   // 点击某行 → 直接选中该行
    m_reactorWin->handleEvent(event, window);
    m_propWin->handleEvent(event, window);
    m_motionWin->handleEvent(event, window);
    m_weaponsWin->handleEvent(event, window);
}

// 该像素是否被 HUD 交互控件占用 —— 供"点 UI 时不开火"判定（见头文件说明）。
// ★ 只算【右下武器框】与【右上⻋钟的可点扇弧】：这两处都是"点了有明确后果"的控件，
//   点它们时不该顺手开炮。★ 车钟刻意只算扇弧、不算包围盒 ——
//   车钟贴在窗口右上角，按包围盒算会吞掉右上一大片扳机，那比"点车钟顺手开一炮"更糟。
bool GameUI::capturesMouse(const sf::Vector2i& pixel) const {
    // ★ 车钟也算了：点扇弧切档位时若同时开炮，等于"换个档就打出一串"（按指示屏蔽）。
    //   但只认扇弧本身，不是包围盒 —— 理由见 capturesPixel 的注释。
    return m_weaponBox->capturesPixel(pixel)
        || m_reactorTelegraph->capturesPixel(pixel);
}
