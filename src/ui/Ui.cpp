#include "Ui.h"
#include "UiTheme.h"
#include "core/audio/UiSound.h"
#include "layout/DefaultLayout.h"
#include "../core/Palette.h"   // 配色真源
#include "../core/Constants.h" // Const::E_D_FUSION_Jpkg（聚变放能率）
#include "../system/propulsion/FusionEngine.h"  // EQUIL_TEMP_MIN/MAX_KEV（平衡温度范围）
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>

using namespace HUDLayout;

namespace {
constexpr float kDebugStripY = 12.f;   // 顶部调试条文字中心 y
}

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
                  20.f, SLIDER_BAR_W, SLIDER_BAR_H, "T EQU", "80", "10",
                  true, SLIDER_BAR, SLIDER_BACKING)
    , m_tabX(tabX), m_topY(topY)
{
    // 核反应贡献比例：传【原始功率 W】，归一化由图表自己做 ⇒ 单位写 "%"
    m_share.addSeries([](const TelemetrySnapshot& s) { return s.fusionPowerDD_W; },
                      Palette::CHART_DD, "DD", "%");
    m_share.addSeries([](const TelemetrySnapshot& s) { return s.fusionPowerDT_W; },
                      Palette::CHART_DT, "DT", "%");
    m_share.addSeries([](const TelemetrySnapshot& s) { return s.fusionPowerDHe3_W; },
                      Palette::CHART_D3HE, "D3He", "%");

    m_fusionPower.addSeries(
        [](const TelemetrySnapshot& s) { return s.fusionPower_MW * 1e6f; },
        CommonLayout::playerBlueAlpha(255), "PFUS", "W");

    m_pressure.addSeries(
        [](const TelemetrySnapshot& s) { return s.reactorPressure_MPa * 1e6f; },
        CommonLayout::playerBlueAlpha(255), "PRES", "Pa");

    m_deutFlowChart.addSeries(
        [](const TelemetrySnapshot& s) { return s.deutFlow_kgs; },
        CommonLayout::playerBlueAlpha(255), "fDEUT", "kg/s");
    m_tempChart.addSeries(
        [](const TelemetrySnapshot& s) { return s.reactorTemp_keV; },
        CommonLayout::playerBlueAlpha(255), "TEMP", "keV");

    // 聚变放能率 = 实际聚变功率 / 输入氘的理论放能上限（百分比）
    m_fusionRate.addSeries(
        [](const TelemetrySnapshot& s) {
            const double cap = Const::E_D_FUSION_Jpkg * s.deutFlow_kgs;   // 输入氘聚变总能（W）
            if (cap <= 0.0) return 0.f;
            return static_cast<float>(s.fusionPower_MW * 1e6 / cap * 100.0);
        },
        CommonLayout::playerBlueAlpha(255), "η", "%");

    m_tabText.setCharacterSize(RKP_TAB_FONT);   // 栏位项字号（比滑动条标签大）
    m_tabText.setLetterSpacing(1.35f);
    for (auto& r : m_numRows) {
        r.label.setCharacterSize(SliderText::LABEL_SIZE);
        r.label.setLetterSpacing(SliderText::LABEL_TRACK);
        r.label.setColor(SLIDER_LABEL);
        r.value.setCharacterSize(SliderText::VALUE_SIZE);
        r.value.setColor(SLIDER_VALUE);
    }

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

void ReactorKinematicsPanel::update(float dt) {
    m_mode.update(dt);
}

void ReactorKinematicsPanel::bind(const TelemetrySnapshot& snap) {
    m_mode.bind(snap);

    m_share.bind(snap);
    m_fusionPower.bind(snap);
    m_pressure.bind(snap);
    m_deutFlowChart.bind(snap);
    m_tempChart.bind(snap);
    m_fusionRate.bind(snap);
    m_schematic.bind(snap);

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
    const float m0 = snap.totalMass_kg;
    const float consumed = std::isfinite(m_burnTime_s)
                         ? (snap.waterFlow_kgs + snap.deutFlow_kgs) * m_burnTime_s : 0.f;
    m_deltaVValid  = m_burnValid && (m0 > 0.f) && (m0 - consumed > 0.f);
    m_deltaV_mps   = m_deltaVValid
                   ? (snap.exhaustVel_mps * std::log(m0 / (m0 - consumed))) : 0.f;
}

ReactorKinematicsPanel::Tab ReactorKinematicsPanel::tabAt(const sf::Vector2f& mouse) const {
    for (int i = 0; i < 2; ++i) {
        const float x = m_tabX + static_cast<float>(i) * (RKP_TAB_W + RKP_TAB_GAP_X);
        if (sf::FloatRect({x, m_topY}, {RKP_TAB_W, RKP_TAB_H}).contains(mouse))
            return (i == 0) ? Tab::Reactor : Tab::Kinematics;
    }
    return Tab::None;
}

bool ReactorKinematicsPanel::handleContentEvent(const sf::Event& event, sf::Vector2f mouse) {
    if (m_expanded == Tab::Reactor) {
        if (m_mode.handleContentEvent(event, mouse, m_modeQueue)) return true;
        if (m_equilTemp.handleEvent(event, mouse)) return true;
    }

    const Tab hit = tabAt(mouse);

    if (event.is<sf::Event::MouseLeft>() || event.is<sf::Event::FocusLost>()) {
        m_schematic.clearHover();
        return false;
    }
    if (event.is<sf::Event::MouseMoved>()) {
        m_hover = hit;
        if (m_expanded == Tab::Kinematics) {
            m_schematic.setHoverAt(mouse, sf::Vector2f(
                RKP_CONTENT_X,
                m_topY + RKP_TAB_H + RKP_TAB_GAP_Y + RKP_FIRST_DY_KINEM));
        } else {
            m_schematic.clearHover();
        }
        return false;
    }
    if (const auto* mb = event.getIf<sf::Event::MouseButtonPressed>()) {
        if (mb->button == sf::Mouse::Button::Left && hit != Tab::None) {
            UiSound::playClick();
            m_expanded = (m_expanded == hit) ? Tab::None : hit;
            m_hover    = hit;
            if (m_expanded != Tab::Kinematics) m_schematic.clearHover();
            return true;
        }
    }
    return false;
}

void ReactorKinematicsPanel::drawTab(sf::RenderWindow& window, Tab tab, int index) {
    sf::Color c = RKP_TAB_IDLE_TEXT;
    if (m_expanded == tab)   c = RKP_TAB_ACTIVE_TEXT;
    else if (m_hover == tab) c = RKP_TAB_HOVER_TEXT;

    const float x = m_tabX + static_cast<float>(index) * (RKP_TAB_W + RKP_TAB_GAP_X);
    m_tabText.setText(tab == Tab::Reactor ? "REACTOR" : "KINEMATICS");
    m_tabText.setColor(c);
    m_tabText.setLeftCentered({x + RKP_TAB_PAD_X, m_topY + RKP_TAB_H * 0.5f});
    m_tabText.draw(window);

    const float labelW = m_tabText.getLocalBounds().size.x;
    const float lineA = (m_expanded == tab) ? 210.f : (m_hover == tab ? 90.f : 0.f);
    if (lineA > 0.f) {
        UiTheme::drawHLine(window, x + RKP_TAB_PAD_X, x + RKP_TAB_PAD_X + labelW,
                           m_topY + RKP_TAB_H - 6.f,
                           UiTheme::paper(static_cast<std::uint8_t>(lineA)), 1.f);
    }
}

void ReactorKinematicsPanel::drawNumber(sf::RenderWindow& window, int row, float y,
                                        const char* label, const std::string& value) {
    if (row < 0 || row >= kNumberRows) return;
    NumberRow& r = m_numRows[row];

    const float cy = y + RKP_NUM_ROW_H * 0.5f;
    r.label.setText(label);
    r.label.setColor(SLIDER_LABEL);
    r.label.setLeftCentered({RKP_CONTENT_X, cy});
    r.label.draw(window);

    r.value.setText(value);
    r.value.setColor(SLIDER_VALUE);
    const float vw = r.value.getLocalBounds().size.x;
    r.value.setLeftCentered({RKP_CONTENT_X + SLIDER_BAR_W - vw, cy});
    r.value.draw(window);
}

float ReactorKinematicsPanel::contentHeight() const {
    // 没有展开栏位、也没有悬停预览：只留栏位行，不预留到内容的间距
    if (m_expanded == Tab::None && m_hover == Tab::None) return RKP_TAB_H;

    const float tabsH = RKP_TAB_H + RKP_TAB_GAP_Y;   // 栏位行 + 与内容的纵向间距
    const Tab full    = m_expanded;
    const Tab preview = (m_expanded == Tab::None) ? m_hover : Tab::None;

    float c = 0.f;   // 栏位行【下方】的内容块高度（含该栏位自己的首行偏移）
    if (full == Tab::Reactor || preview == Tab::Reactor) {
        c = RKP_FIRST_DY_REACTOR + m_share.contentHeight() + RKP_CHART_GAP
          + m_fusionPower.contentHeight();
        if (full == Tab::Reactor)
            c += RKP_CHART_GAP + m_pressure.contentHeight()
               + RKP_CHART_GAP + m_deutFlowChart.contentHeight()
               + RKP_CHART_GAP + m_tempChart.contentHeight()
               + RKP_CHART_GAP + m_fusionRate.contentHeight()
               + RKP_CHART_ROW_GAP + RKP_SLIDER_BLOCK_H;
    } else if (full == Tab::Kinematics || preview == Tab::Kinematics) {
        c = RKP_FIRST_DY_KINEM + PropulsionSchematic::kHeight
          + ((full == Tab::Kinematics) ? 2.f * RKP_NUM_ROW_H : 0.f);
    }
    return tabsH + std::max(c, 0.f);
}

// 运动学栏位比反应堆窄：卡片不为了空栏位留白（宽度判据与 contentHeight 同一套）
float ReactorKinematicsPanel::contentWidth() const {
    if (m_expanded == Tab::None && m_hover == Tab::None) return RKP_TAB_ONLY_W;

    const Tab preview = (m_expanded == Tab::None) ? m_hover : Tab::None;
    return (m_expanded == Tab::Reactor || preview == Tab::Reactor) ? RKP_WIN_W : RKP_KIN_W;
}

void ReactorKinematicsPanel::render(sf::RenderWindow& window) {
    drawTab(window, Tab::Reactor, 0);
    drawTab(window, Tab::Kinematics, 1);

    const Tab full    = m_expanded;
    const Tab preview = (m_expanded == Tab::None) ? m_hover : Tab::None;
    const float cx = RKP_CONTENT_X;
    float y = m_topY + RKP_TAB_H + RKP_TAB_GAP_Y;

    if (full == Tab::Reactor || preview == Tab::Reactor) {
        y += RKP_FIRST_DY_REACTOR;
        m_share.setPosition(cx, y);
        m_share.render(window);
        y += m_share.contentHeight() + RKP_CHART_GAP;
        m_fusionPower.setPosition(cx, y);
        m_fusionPower.render(window);
        // 预览与展开共用同一个模式列，原样显示当前档位。
        m_mode.layoutAt(sf::Vector2f(
            RKP_CONTENT_X + RKP_MODE_DX,
            m_topY + RKP_TAB_H + RKP_TAB_GAP_Y + RKP_FIRST_DY_REACTOR));
        m_mode.render(window);
        if (full == Tab::Reactor) {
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

            y += m_fusionRate.contentHeight() + RKP_CHART_ROW_GAP;
            m_equilTemp.setPosition(sf::Vector2f(cx, y));
            m_equilTemp.render(window, m_equilTempVal, 0.f, m_equilTempVal, "keV");

        }
    } else if (full == Tab::Kinematics || preview == Tab::Kinematics) {
        y += RKP_FIRST_DY_KINEM;
        m_schematic.render(window, sf::Vector2f(cx, y));
        y += PropulsionSchematic::kHeight;
        if (full == Tab::Kinematics) {
            drawNumber(window, 0, y, "TIME",
                       m_burnValid
                           ? outputFormat::numFormat(m_burnTime_s, "s", outputFormat::Style::Prefix)
                           : std::string("--"));
            y += RKP_NUM_ROW_H;
            drawNumber(window, 1, y, "dV",
                       m_deltaVValid
                           ? outputFormat::numFormat(m_deltaV_mps, "m/s", outputFormat::Style::Prefix)
                           : std::string("--"));
        }
    }
}


GameUI::GameUI()
{
    // 左上：可拖拽的信息框（只装只读信息）
    m_reactorKinWin = std::make_unique<HudWindow>(sf::FloatRect());
    m_reactorKinWin->setTitle("REACTOR / KINEMATICS");

    // 左上：反应堆 / 运动学 合并栏位面板
    auto tabPanel = std::make_unique<ReactorKinematicsPanel>(RKP_TAB_X, RKP_TOP_Y);
    m_tabPanelObs = tabPanel.get();   // 观察指针：对象随后归 Panel 所有
    m_reactorKinWin->panel().instruments().push_back(std::move(tabPanel));
    m_reactorKinWin->setContentEventSink(
        [this](const sf::Event& e, sf::Vector2f p) {
            return m_tabPanelObs && m_tabPanelObs->handleContentEvent(e, p);
        });


    m_fpsText.setText("-- FPS");   // 位置由 layoutForWindow 锚定在顶部细条右侧
    m_fpsText.setCharacterSize(14);
    m_fpsText.setLetterSpacing(1.3f);
    m_fpsText.setColor(UiTheme::paper(92));

    // 顶部统计行：与帧率同一行，左对齐到屏幕左边距（见 anchorStats）
    m_statsText.setText("");
    m_statsText.setCharacterSize(14);
    m_statsText.setLetterSpacing(1.3f);
    m_statsText.setColor(UiTheme::paper(70));
}

void GameUI::update(float deltaTime, const TelemetrySnapshot& snap) {
    m_reactorKinWin->update(deltaTime);

    m_reactorKinWin->panel().bind(snap);
    if (m_tabPanelObs) m_tabPanelObs->update(deltaTime);
    m_pwrVal = snap.throttle * 100.f;       // 无量纲百分比
    m_abVal  = snap.afterburner * 100.f;
    m_gauge.setValues(m_pwrVal, m_abVal);

    // 左下：终端面板（斜发/垂发/水平/主炮/近防 + 全局模式），版面与 hitbox 在此重建
    m_termHud.update(deltaTime, snap);
    refreshWindowBases();
}

void GameUI::render(sf::RenderWindow& window) {
    m_reactorKinWin->render(window);
    m_gauge.draw(window);
    // 左上卡片展开后若会盖到左下武器卡片，则武器卡片让位；不重叠时两块都在
    if (!armamentHidden()) m_termHud.render(window);
    renderFps(window);
}

void GameUI::updateHover(const sf::RenderWindow& window) {
    m_termHud.updateHover(window);
}

bool GameUI::hidesCrosshairReadout() const {
    if (m_tabPanelObs && m_reactorKinWin && !m_reactorKinWin->isCollapsed()
        && m_tabPanelObs->showsHoverPreview())
        return true;
    return !armamentHidden() && m_termHud.isHovered();
}

// 画帧率与顶部调试条：调试条由 F3 开关。
// ★ 调用方负责把视图设成屏幕像素坐标（与 render 同一套）。
void GameUI::renderFps(sf::RenderWindow& window) {
    m_fpsText.draw(window);
    if (m_statsVisible) m_statsText.draw(window);
}

void GameUI::layoutForWindow(const sf::RenderWindow& window) {
    m_winSize = window.getSize();
    m_reactorKinWin->panel().layoutForWindow(window);
    // 底部居中：PROPULSION 卡片，底边距窗口下缘 SCREEN_MARGIN
    const float winW = static_cast<float>(m_winSize.x);
    const float winH = static_cast<float>(m_winSize.y);
    m_gauge.setCenter({winW * 0.5f,
                       winH - SCREEN_MARGIN - DualBarGaugeLayout::CARD_H * 0.5f});
    refreshWindowBases();
    const float fpsW = m_fpsText.getLocalBounds().size.x;
    m_fpsText.setLeftCentered(sf::Vector2f(
        static_cast<float>(m_winSize.x) - SCREEN_MARGIN - fpsW, kDebugStripY));
    anchorStats();
}

// 调试统计是一条屏幕顶部细条：左对齐到屏幕左边距，与右上角的帧率读数同一行。
void GameUI::anchorStats() {
    m_statsText.setLeftCentered(sf::Vector2f(SCREEN_MARGIN, kDebugStripY));
}

void GameUI::refreshWindowBases() {
    const float h = static_cast<float>(m_winSize.y);

    // 左上：合并栏位面板（高度随栏位状态变化：悬浮预览 < 展开）
    const float rkpH = m_tabPanelObs ? m_tabPanelObs->contentHeight() : 0.f;
    const float rkpW = m_tabPanelObs ? m_tabPanelObs->contentWidth() : RKP_WIN_W;
    m_reactorKinWin->setBase(sf::FloatRect(
        {SCREEN_MARGIN + HUD_WINDOW_PAD, RKP_TOP_Y}, {rkpW, rkpH}));

    // 左下：终端面板；★ 传【左下角】—— 底部锚定，内容多了向上长
    m_termHud.setAnchor(sf::Vector2f(
        SCREEN_MARGIN, h - SCREEN_MARGIN));
}

void GameUI::setFPS(float fps) {
    char buf[16];
    snprintf(buf, sizeof(buf), "%d FPS", static_cast<int>(fps));
    m_fpsText.setText(buf);
}

void GameUI::setStats(const char* stats) {
    m_statsText.setText(stats ? stats : "");
    anchorStats();
}

bool GameUI::handleEvent(const sf::Event& event, const sf::RenderWindow& window) {
    bool used = false;

    // 终端面板：命中即写命令队列（模式 / 斜发组开关 / 选弹 / 选槽）
    if (!armamentHidden() &&
        m_termHud.handleEvent(event, window, m_cmdQueue)) used = true;

    if (m_reactorKinWin->handleEvent(event, window)) used = true;

    if (m_tabPanelObs) {
        for (auto& c : m_tabPanelObs->modeQueue().drain())
            m_cmdQueue.push(c);

        float keV = 0.f;
        if (m_tabPanelObs->takeEquilTempRequest(keV))
            m_cmdQueue.push(UICommandType::SetReactorEquilTemp, 0, keV);
    }

    return used;
}

// 左上栏位卡片的下缘 = 内容基区顶 + 内容高 + 外扩；左下武器卡片的上缘 = 窗口高 − 下边距 − 面板高。
bool GameUI::armamentHidden() const {
    if (!m_tabPanelObs || !m_reactorKinWin) return false;
    if (m_reactorKinWin->isCollapsed()) return false;   // 折叠后只剩标题栏，不会盖到
    const float cardBottom = RKP_TOP_Y + m_tabPanelObs->contentHeight() + HUD_WINDOW_PAD;
    const float armTop = static_cast<float>(m_winSize.y) - SCREEN_MARGIN - m_termHud.panelHeight();
    return cardBottom + PANEL_GAP > armTop;
}
