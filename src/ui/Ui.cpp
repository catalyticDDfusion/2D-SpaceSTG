#include "Ui.h"
#include "UiTheme.h"
#include "layout/DefaultLayout.h"
#include "../core/Palette.h"   // 配色真源
#include "../core/Constants.h" // Const::E_D_FUSION_Jpkg（聚变放能率）
#include "../system/propulsion/FusionEngine.h"  // EQUIL_TEMP_MIN/MAX_KEV（平衡温度范围）
#include "Utility.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>

using namespace HUDLayout;
using namespace AmmoSelectLayout;   // 右下弹种面板常量
namespace BCL = BottomCenterLayout; // 屏幕下方居中组（竖滑条 + 小地图）

// ============================================================
// ReactorKinematicsPanel（左上角：反应堆 / 运动学 两栏位）
// ============================================================

ReactorKinematicsPanel::ReactorKinematicsPanel(float tabX, float topY)
    : m_share(0.f, 0.f)
    , m_fusionPower(0.f, 0.f)
    , m_pressure(0.f, 0.f)
    , m_deutFlowChart(0.f, 0.f)
    , m_tempChart(0.f, 0.f)
    , m_fusionRate(0.f, 0.f)
    , m_equilTemp(static_cast<float>(FusionEngine::EQUIL_TEMP_MIN_KEV),
                  static_cast<float>(FusionEngine::EQUIL_TEMP_MAX_KEV),
                  20.f, SLIDER_BAR_W, SLIDER_BAR_H, "T EQU", "    80", "10",
                  true, SLIDER_BAR, SLIDER_BACKING)
    , m_deutFlow(-3, 0, SLIDER_BAR_W, LOGBAR_H, "fDEUT", false, SLIDER_BAR, SLIDER_BACKING)
    , m_h2o(0.f, 100.f, 0.f, SLIDER_BAR_W, SLIDER_BAR_H, "H2O", "100%", "0%",
            false, SLIDER_BAR, SLIDER_BACKING)
    , m_deut(0.f, 100.f, 100.f, SLIDER_BAR_W, SLIDER_BAR_H, "DEUT", "100%", "0%",
             false, SLIDER_BAR, SLIDER_BACKING)
    , m_veBar(3, 7, SLIDER_BAR_W, LOGBAR_H, "Ve", false, SLIDER_BAR, SLIDER_BACKING)
    , m_waterFlow(-1, 3, SLIDER_BAR_W, LOGBAR_H, "fH2O", false, SLIDER_BAR, SLIDER_BACKING)
    , m_flow(-3, 3, SLIDER_BAR_W, LOGBAR_H, "flow", false, SLIDER_BAR, SLIDER_BACKING)
    , m_tabX(tabX), m_topY(topY)
{
    // 核反应贡献比例：传【原始功率 W】，归一化由图表自己做 ⇒ 单位写 "%"
    // ★堆叠面积 ⇒ 三色不透明（半透明会互相透出）
    m_share.addSeries([](const TelemetrySnapshot& s) { return s.fusionPowerDD_W; },
                      Palette::CHART_DD, "DD", "%");
    m_share.addSeries([](const TelemetrySnapshot& s) { return s.fusionPowerDT_W; },
                      Palette::CHART_DT, "DT", "%");
    m_share.addSeries([](const TelemetrySnapshot& s) { return s.fusionPowerDHe3_W; },
                      Palette::CHART_D3HE, "D3He", "%");

    // 聚变功率：值/单位传【基单位】W（numFormat 自带 SI 前缀）
    m_fusionPower.addSeries(
        [](const TelemetrySnapshot& s) { return s.fusionPower_MW * 1e6f; },
        CommonLayout::playerBlueAlpha(255), "PFUS", "W");

    // 压强：值/单位都传【基单位】（numFormat 自带 SI 前缀）
    m_pressure.addSeries(
        [](const TelemetrySnapshot& s) { return s.reactorPressure_MPa * 1e6f; },
        CommonLayout::playerBlueAlpha(255), "PRES", "Pa");

    // 氘流率 / 温度：反应堆栏位改用折线（原来分别是对数条 / 线性滑条）
    m_deutFlowChart.addSeries(
        [](const TelemetrySnapshot& s) { return s.deutFlow_kgs; },
        CommonLayout::playerBlueAlpha(255), "fDEUT", "kg/s");
    m_tempChart.addSeries(
        [](const TelemetrySnapshot& s) { return s.reactorTemp_keV; },
        CommonLayout::playerBlueAlpha(255), "TEMP", "keV");

    // 聚变放能率 = 实际聚变功率 / 输入氘的理论放能上限（百分比）
    //   理论上限 = 能量密度常数 × 氘流率（见 Const::E_D_FUSION_Jpkg）
    m_fusionRate.addSeries(
        [](const TelemetrySnapshot& s) {
            const double cap = Const::E_D_FUSION_Jpkg * s.deutFlow_kgs;   // 输入氘聚变总能（W）
            if (cap <= 0.0) return 0.f;                                   // 无氘输入 → 不判
            return static_cast<float>(s.fusionPower_MW * 1e6 / cap * 100.0);
        },
        CommonLayout::playerBlueAlpha(255), "η", "%");

    m_tabText.setCharacterSize(RKP_TAB_FONT);   // 栏位项字号（比滑动条标签大）
    m_tabText.setLetterSpacing(1.35f);
    m_numLabel.setCharacterSize(24);
    m_numValue.setCharacterSize(24);

    // ── 平衡温度拖动条（反应堆栏位底部，唯一可拖动的条）──
    //   拖动只更新本地设定值并置脏；由 GameUI 取走转成命令（见 takeEquilTempRequest）。
    m_equilTemp.setDraggable(true);
    m_equilTemp.setOnChange([this](float keV) {
        m_equilTempVal   = keV;
        m_equilTempDirty = true;
    });
}

bool ReactorKinematicsPanel::takeEquilTempRequest(float& keV) {
    if (!m_equilTempDirty) return false;
    m_equilTempDirty = false;
    keV = m_equilTempVal;
    return true;
}

void ReactorKinematicsPanel::bind(const TelemetrySnapshot& snap) {
    // 图表每帧 bind（采样节拍在基类）—— 不因未显示而漏采历史
    m_share.bind(snap);
    m_fusionPower.bind(snap);
    m_pressure.bind(snap);
    m_deutFlowChart.bind(snap);
    m_tempChart.bind(snap);
    m_fusionRate.bind(snap);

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
    // 栏位项【横排】在顶部：Reactor 在左、Kinematics 在其右
    for (int i = 0; i < 2; ++i) {
        const float x = m_tabX + static_cast<float>(i) * (RKP_TAB_W + RKP_TAB_GAP_X);
        if (sf::FloatRect({x, m_topY}, {RKP_TAB_W, RKP_TAB_H}).contains(mouse))
            return (i == 0) ? Tab::Reactor : Tab::Kinematics;
    }
    return Tab::None;
}

bool ReactorKinematicsPanel::handleContentEvent(const sf::Event& event, sf::Vector2f mouse) {
    // 拖动条优先：命中就消费掉 —— 既不会误触栏位切换，也不会被窗口整体拖拽抢走。
    //（mouse 为内容坐标，与滑条 setPosition 同一坐标系；仅展开态才有这条）
    if (m_expanded == Tab::Reactor && m_equilTemp.handleEvent(event, mouse)) return true;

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

void ReactorKinematicsPanel::drawTab(sf::RenderWindow& window, Tab tab, int index) {
    // 无底色：栏位项就是一行文字，状态用文字颜色 + 下划线表达
    sf::Color c = RKP_TAB_IDLE_TEXT;
    if (m_expanded == tab)   c = RKP_TAB_ACTIVE_TEXT;
    else if (m_hover == tab) c = RKP_TAB_HOVER_TEXT;

    const float x = m_tabX + static_cast<float>(index) * (RKP_TAB_W + RKP_TAB_GAP_X);
    m_tabText.setText(tab == Tab::Reactor ? "REACTOR" : "KINEMATICS");
    m_tabText.setColor(c);
    m_tabText.setLeftCentered({x + RKP_TAB_PAD_X, m_topY + RKP_TAB_H * 0.5f});
    m_tabText.draw(window);

    // 展开态下划线；悬浮态画一条更淡的预习线
    const float labelW = m_tabText.getLocalBounds().size.x;
    const float lineA = (m_expanded == tab) ? 210.f : (m_hover == tab ? 90.f : 0.f);
    if (lineA > 0.f) {
        UiTheme::drawHLine(window, x + RKP_TAB_PAD_X, x + RKP_TAB_PAD_X + labelW,
                           m_topY + RKP_TAB_H - 6.f,
                           UiTheme::paper(static_cast<std::uint8_t>(lineA)), 1.f);
    }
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
    const float tabsH = RKP_TAB_H + RKP_TAB_GAP_Y;   // 栏位行 + 与内容的纵向间距
    const Tab full    = m_expanded;
    const Tab preview = (m_expanded == Tab::None) ? m_hover : Tab::None;

    float c = 0.f;   // 栏位行【下方】的内容块高度（含该栏位自己的首行偏移）
    if (full == Tab::Reactor || preview == Tab::Reactor) {
        c = RKP_FIRST_DY_REACTOR + m_share.contentHeight() + RKP_CHART_GAP
          + m_fusionPower.contentHeight();
        if (full == Tab::Reactor)   // 展开才追：压强 / 氘流率 / 温度 / 放能率
            c += RKP_CHART_GAP + m_pressure.contentHeight()
               + RKP_CHART_GAP + m_deutFlowChart.contentHeight()
               + RKP_CHART_GAP + m_tempChart.contentHeight()
               + RKP_CHART_GAP + m_fusionRate.contentHeight()
               + RKP_CHART_ROW_GAP + LEFT_READOUT_DY;   // + 平衡温度拖动条
    } else if (full == Tab::Kinematics || preview == Tab::Kinematics) {
        c = RKP_FIRST_DY_KINEM + ((full == Tab::Kinematics)
          ? (6.f * LEFT_READOUT_DY + 2.f * RKP_NUM_ROW_H)   // 6 条 + 时间/Δv 两行
          : LEFT_READOUT_DY);                               // 预览：仅剩余水
    }
    return tabsH + std::max(c, 0.f);
}

void ReactorKinematicsPanel::render(sf::RenderWindow& window) {
    // 栏位项（顶部横排）—— 先画，内容自其下方开始
    drawTab(window, Tab::Reactor, 0);
    drawTab(window, Tab::Kinematics, 1);

    const Tab full    = m_expanded;
    const Tab preview = (m_expanded == Tab::None) ? m_hover : Tab::None;
    const float cx = RKP_CONTENT_X;
    float y = m_topY + RKP_TAB_H + RKP_TAB_GAP_Y;   // 内容起点：栏位行之下

    if (full == Tab::Reactor || preview == Tab::Reactor) {
        y += RKP_FIRST_DY_REACTOR;   // 反应堆首行偏移（独立）
        // 悬浮预览 = 比例 + 聚变功率（上下两张）；展开 = 再追压强/氘流率/温度/放能率
        m_share.setPosition(cx, y);
        m_share.render(window);
        y += m_share.contentHeight() + RKP_CHART_GAP;   // 图 → 图：小间隙
        m_fusionPower.setPosition(cx, y);
        m_fusionPower.render(window);
        if (full == Tab::Reactor) {
            // 展开才有的四张图：压强 / 氘流率 / 温度 / 聚变放能率（图→图统一小间隙）
            y += m_fusionPower.contentHeight() + RKP_CHART_GAP;
            m_pressure.setPosition(cx, y);
            m_pressure.render(window);
            y += m_pressure.contentHeight() + RKP_CHART_GAP;
            m_deutFlowChart.setPosition(cx, y);
            m_deutFlowChart.render(window);
            y += m_deutFlowChart.contentHeight() + RKP_CHART_GAP;
            m_tempChart.setPosition(cx, y);
            m_tempChart.render(window);
            y += m_tempChart.contentHeight() + RKP_CHART_GAP;
            m_fusionRate.setPosition(cx, y);
            m_fusionRate.render(window);

            // 平衡温度拖动条：滑条标签浮在条上方 ⇒ 图→条行另留间隔
            y += m_fusionRate.contentHeight() + RKP_CHART_ROW_GAP;
            m_equilTemp.setPosition(sf::Vector2f(cx, y));
            m_equilTemp.render(window, m_equilTempVal);
        }
    } else if (full == Tab::Kinematics || preview == Tab::Kinematics) {
        y += RKP_FIRST_DY_KINEM;   // 运动学首行偏移（独立）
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
// GameUI
// ============================================================

GameUI::GameUI()
    : m_pwrSlider(25.f, 400.f, 100.f, VSLIDER_BAR_W, VSLIDER_BAR_H, "PWR", "400%", "25%",
                  true, WidgetLayout::VSLIDER_BAR, WidgetLayout::VSLIDER_BACKING,
                  WidgetLayout::VSLIDER_PENDING)
    , m_abSlider(0.f, 100.f, 0.f, VSLIDER_BAR_W, VSLIDER_BAR_H, "AB", "100%", "0%",
                 true, WidgetLayout::VSLIDER_BAR, WidgetLayout::VSLIDER_BACKING,
                 WidgetLayout::VSLIDER_PENDING)
{
    // 左上：可拖拽的信息框（只装只读信息）
    m_reactorKinWin = std::make_unique<HudWindow>(sf::FloatRect());
    m_reactorKinWin->setTitle("REACTOR / KINEMATICS");

    // 左上：反应堆 / 运动学 合并栏位面板
    auto tabPanel = std::make_unique<ReactorKinematicsPanel>(RKP_TAB_X, RKP_TOP_Y);
    m_tabPanelObs = tabPanel.get();   // 观察指针：对象随后归 Panel 所有
    m_reactorKinWin->panel().instruments().push_back(std::move(tabPanel));
    // 栏位悬浮/点击靠窗口内容事件转发（HudWindow 不收 CommandQueue；栏位是纯内部状态）
    m_reactorKinWin->setContentEventSink(
        [this](const sf::Event& e, sf::Vector2f p) {
            return m_tabPanelObs && m_tabPanelObs->handleContentEvent(e, p);
        });

    // 反应堆车钟：右上角为圆心，交互控件，不进框（避免拖拽与点击冲突）
    m_reactorTelegraph = std::make_unique<ReactorTelegraphControl>();

    m_fpsText.setText("-- FPS");   // 位置由 layoutForWindow 右上锚定
    m_fpsText.setCharacterSize(14);
    m_fpsText.setLetterSpacing(1.3f);
    m_fpsText.setColor(UiTheme::paper(92));
}

void GameUI::update(float deltaTime, const TelemetrySnapshot& snap) {
    // 先推进折叠动画，再绑定数据（折叠态不影响数据采集）
    m_reactorKinWin->update(deltaTime);

    m_reactorKinWin->panel().bind(snap);
    m_pwrVal = snap.throttle * 100.f;       // 无量纲百分比
    m_abVal  = snap.afterburner * 100.f;
    refreshAmmoSelect(snap);   // 弹种面板数据（高度随数据变 → 位置跟着重排）
    refreshWindowBases();

    // 车钟：与左上角面板【联动】——点开/悬浮【反应堆】栏位才显示（运动学栏位不出钟）；
    // ★ 实际档位未到 IDLE/FLANK（冷堆 / 启动中）时【强制显示】，到档后自行取消。
    const char* mode = snap.reactorMode;
    const bool  reactorUp = mode && (std::strcmp(mode, "IDLE") == 0 ||
                                     std::strcmp(mode, "FLANK") == 0);
    m_telegraphVisible = (mode && !reactorUp) ||
        (m_tabPanelObs && (m_tabPanelObs->reactorOpen() ||
                           m_tabPanelObs->reactorHovered()));
    // 读当前档位 + 推进游标弹簧（隐藏时也保持同步，避免显示瞬间游标跳）
    m_reactorTelegraph->bind(snap);
    m_reactorTelegraph->update(deltaTime);
}

// 快照 → 弹种面板数据。组序固定 = WeaponGroup 顺序（0 主炮 / 1 反舰弹 / 2 拦截弹 / 3 CIWS）。
// 列：0 = 拦截弹 + CIWS（左），1 = 主炮 + 反舰弹（右）。点击结果按组号映射回指令。
void GameUI::refreshAmmoSelect(const TelemetrySnapshot& snap) {
    std::vector<AmmoSelectWidget::Group> groups;
    groups.reserve(4);

    auto modeOf = [&](WeaponGroup g) {
        return static_cast<int>(snap.weaponMode[weaponGroupIndex(g)]);
    };
    auto makeItem = [](const char* name, const char* id, float ammo, float cap, bool dead) {
        AmmoSelectWidget::Item it;
        it.name = (name && *name) ? name : "--";
        it.id   = (id   && *id)   ? id   : "";
        it.ammo = ammo;
        it.cap  = cap;
        it.dead = dead;   // 栏位失能 → 备弹条改红
        return it;
    };

    // ① 主炮（右列上）：以首门主炮槽表为准（切换是全舰统一的，显示哪门都一样）
    AmmoSelectWidget::Group gun;
    gun.title = "主炮"; gun.column = 1; gun.mode = modeOf(WeaponGroup::Gun);
    if (!snap.mainGuns.empty()) {
        const auto& t = snap.mainGuns.front();
        const bool dead = !t.alive;          // ★ 主炮多门先用首门数据：首门失能 → 本栏位标红
        gun.selected = t.currentSlot;
        for (const auto& s : t.slots)
            gun.items.push_back(makeItem(s.name, nullptr, s.ammo, s.capacity, dead));
    }
    groups.push_back(std::move(gun));

    // ② 反舰弹（右列下）：只列对舰任务候选（双角色弹会同时出现在这里与拦截弹）
    AmmoSelectWidget::Group asmG;
    asmG.title = "反舰弹"; asmG.column = 1; asmG.mode = modeOf(WeaponGroup::AntiShip);
    for (const auto& m : snap.missiles) {
        if (!m.asmCandidate) continue;
        if (m.asmSelected) asmG.selected = static_cast<int>(asmG.items.size());
        asmG.items.push_back(makeItem(m.name, m.id,
                                      static_cast<float>(m.count),
                                      static_cast<float>(m.capacity),
                                      !snap.missileLaunchCapable));   // 发射管全毁 → 标红
    }
    groups.push_back(std::move(asmG));

    // ③ 拦截弹（左列上）：只列拦截任务候选
    AmmoSelectWidget::Group itc;
    itc.title = "拦截弹"; itc.column = 0; itc.mode = modeOf(WeaponGroup::Interceptor);
    for (const auto& m : snap.missiles) {
        if (!m.interceptorCandidate) continue;
        if (m.interceptorSelected) itc.selected = static_cast<int>(itc.items.size());
        itc.items.push_back(makeItem(m.name, m.id,
                                     static_cast<float>(m.count),
                                     static_cast<float>(m.capacity),
                                     !snap.missileLaunchCapable));   // 发射管全毁 → 标红
    }
    groups.push_back(std::move(itc));

    // ④ CIWS（左列下）：【逐门】一栏位（不共用备弹），大条横切成 N 段各示一门，数字取合计。
    //    每门 Ciws 只 addAmmoSlot 一次 ⇒ 取首槽；无别的弹种 → 小条行留空。
    AmmoSelectWidget::Group ciws;
    ciws.title = "近防炮"; ciws.column = 0; ciws.mode = modeOf(WeaponGroup::Ciws);
    ciws.segmented = true;
    for (const auto& t : snap.ciwsGuns) {
        const float a = t.slots.empty() ? 0.f : t.slots.front().ammo;
        const float c = t.slots.empty() ? 0.f : t.slots.front().capacity;
        const char* nm = t.slots.empty() ? "近防炮" : t.slots.front().name;
        ciws.items.push_back(makeItem(nm, nullptr, a, c, !t.alive));   // 逐门：该门阵亡 → 该段标红
    }
    groups.push_back(std::move(ciws));

    m_ammoSelect.setData(std::move(groups));
}

void GameUI::render(sf::RenderWindow& window) {
    m_reactorKinWin->render(window);
    // 单位传 "%"：走 numFormat 显示成 "51.4%"（不传单位就是裸 %g 数字）
    m_pwrSlider.render(window, m_pwrVal, 0.f, m_pwrVal, "%");
    m_abSlider.render(window, m_abVal, 0.f, m_abVal, "%");
    if (m_telegraphVisible) m_reactorTelegraph->render(window);
    m_ammoSelect.render(window);
    m_fpsText.draw(window);
}

void GameUI::layoutForWindow(const sf::RenderWindow& window) {
    m_winSize = window.getSize();
    m_reactorKinWin->panel().layoutForWindow(window);   // 内容自身布局（不变）
    m_reactorTelegraph->layoutForWindow(window);
    // 下方居中组：两条竖滑条（功率 Z/X、加力 LShift/LCtrl），位置由 BottomCenterLayout 算
    const float winW = static_cast<float>(m_winSize.x);
    const float top  = static_cast<float>(m_winSize.y) - BCL::BOTTOM - VSLIDER_BAR_H;
    m_pwrSlider.setPosition(sf::Vector2f(BCL::pwrX(winW), top));
    m_abSlider .setPosition(sf::Vector2f(BCL::abX(winW),  top));
    refreshWindowBases();
    // FPS：右上角极淡的小字（避开中央战场与左上信息窗）
    const float fpsW = m_fpsText.getLocalBounds().size.x;
    m_fpsText.setLeftCentered(sf::Vector2f(
        static_cast<float>(m_winSize.x) - 48.f - fpsW, 30.f));
}

// 各窗口内容基区（未拖动时的包围盒）——窗口只负责把它框起来
void GameUI::refreshWindowBases() {
    const float h = static_cast<float>(m_winSize.y);

    // 左上：合并栏位面板（高度随栏位状态变化：悬浮预览 < 展开）
    const float rkpH = m_tabPanelObs ? m_tabPanelObs->contentHeight() : 0.f;
    m_reactorKinWin->setBase(sf::FloatRect(
        {HUD_WINDOW_PAD, RKP_TOP_Y}, {RKP_WIN_W, rkpH}));

    // 左下：弹种面板；★ 传【左下角】—— 底部锚定，展开向上长
    m_ammoSelect.setPosition(sf::Vector2f(
        AmmoSelectLayout::LEFT_MARGIN,
        h - AmmoSelectLayout::BOTTOM_MARGIN));
}

void GameUI::setFPS(float fps) {
    char buf[16];
    snprintf(buf, sizeof(buf), "%d FPS", static_cast<int>(fps));
    m_fpsText.setText(buf);
}

bool GameUI::handleEvent(const sf::Event& event, const sf::RenderWindow& window) {
    bool used = false;   // 是否有子控件消费了本次事件

    if (m_telegraphVisible && m_reactorTelegraph->handleEvent(event, window, m_cmdQueue))
        used = true;

    // 弹种面板：点小条 → 点名选中；点模式按钮 → 三态循环（组号 = WeaponGroup）
    if (const auto pick = m_ammoSelect.handleEvent(event, window)) {
        used = true;
        if (pick->kind == AmmoSelectWidget::Pick::Kind::ModeButton) {
            const int next = (m_ammoSelect.groupMode(pick->group) + 1) % 3;
            m_cmdQueue.push2(UICommandType::SetWeaponMode, pick->group, next);
        } else if (pick->group == static_cast<int>(WeaponGroup::Gun)) {
            m_cmdQueue.push(UICommandType::GunSelectSlot, pick->item);
        } else if (pick->group == static_cast<int>(WeaponGroup::AntiShip) ||
                   pick->group == static_cast<int>(WeaponGroup::Interceptor)) {
            if (const auto* it = m_ammoSelect.itemAt(pick->group, pick->item)) {
                const UICommandType t = (pick->group == static_cast<int>(WeaponGroup::AntiShip))
                                            ? UICommandType::MissileSelectAmmo
                                            : UICommandType::InterceptorSelectAmmo;
                m_cmdQueue.push(t, 0, 0.f, it->id.c_str());
            }
        }   // WeaponGroup::Ciws 无小条 → 不会有点击
    }

    if (m_reactorKinWin->handleEvent(event, window)) used = true;

    // 反应堆平衡温度拖动条：拖动产生的变更 → 转成一条命令
    if (m_tabPanelObs) {
        float keV = 0.f;
        if (m_tabPanelObs->takeEquilTempRequest(keV))
            m_cmdQueue.push(UICommandType::SetReactorEquilTemp, 0, keV);
    }

    return used;
}
