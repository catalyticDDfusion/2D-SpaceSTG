#pragma once
#include "HudWindow.h"
#include "LineChart.h"
#include "PieShareChart.h"
#include "ReactorTelegraph.h"
#include "Widget.h"
#include "DualBarGauge.h"      // 底部：功率/加力 双横条仪表（一个组件、两根条）
#include "hud/TerminalHud.h"    // 左下：终端风格 HUD 面板（斜发/垂发/水平/主炮/近防）
#include "../contract/CommandQueue.h"
#include "core/Instrument.h"
#include "core/Panel.h"
#include "../contract/TelemetrySnapshot.h"
#include <SFML/Graphics.hpp>
#include <memory>
#include <vector>

// ============================================================
// PropulsionSchematic — 运动学展开态：推进流程示意
// ============================================================
class PropulsionSchematic {
public:
  static constexpr float kHeight = 460.f;   // 内容局部高度（含底部留白）
  PropulsionSchematic();
  void bind(const TelemetrySnapshot &snap);
  void setHoverAt(sf::Vector2f mouse, sf::Vector2f origin);
  void clearHover() { m_hoverDeut = m_hoverWater = false; }
  void render(sf::RenderWindow &window, sf::Vector2f origin);

private:
  float m_waterKg = 0.f, m_waterMaxKg = 0.f;
  float m_deutKg = 0.f, m_deutMaxKg = 0.f;
  float m_waterFlow_kgs = 0.f, m_deutFlow_kgs = 0.f;
  float m_fusionPower_MW = 0.f;
  float m_thrust_N = 0.f, m_exhaustVel_mps = 0.f;

  TextRender m_deutLabel, m_deutValue;
  TextRender m_waterLabel, m_waterValue;
  TextRender m_reactorLabel, m_nozzleLabel, m_powerValue;
  TextRender m_thrustValue, m_veValue;
  TextRender m_deutFlowText, m_waterFlowText;
  bool m_hoverDeut = false, m_hoverWater = false;   // 鼠标悬停罐心读数切质量
};

// ============================================================
// 具体 Instrument 实现
// ============================================================

// ============================================================
// 左上角：合并栏位面板（反应堆 / 运动学）
// ============================================================
// 左列 = 两个栏位项，右列 = 当前栏位内容（纵向堆叠）。
// 内容事件由 HudWindow 转发（见 setContentEventSink），坐标为内容坐标。
// ============================================================

class ReactorKinematicsPanel : public Instrument {
public:
  ReactorKinematicsPanel(float tabX, float topY);
  void bind(const TelemetrySnapshot &snap) override;
  void update(float dt);                 // 模式列的呼吸高亮
  void render(sf::RenderWindow &window) override;
  bool handleContentEvent(const sf::Event &event, sf::Vector2f mouse);
  float contentHeight() const;
  float contentWidth() const;
  bool reactorOpen() const { return m_expanded == Tab::Reactor; }
  bool reactorHovered() const { return m_hover == Tab::Reactor; }
  bool showsHoverPreview() const { return m_expanded == Tab::None && m_hover != Tab::None; }
  bool takeEquilTempRequest(float& keV);
  CommandQueue& modeQueue() { return m_modeQueue; }

private:
  enum class Tab { None, Reactor, Kinematics };
  Tab tabAt(const sf::Vector2f &mouse) const;
  void drawTab(sf::RenderWindow &window, Tab tab, int index);   // index: 0 = 左，1 = 右
  void drawNumber(sf::RenderWindow &window, int row, float y, const char *label,
                  const std::string &value);

  // ── 反应堆栏位 ──（★ 预览=比例+聚变功率两张；展开后 6 张竖排：比例/功率/压强/氘流率/温度/放能率）
  PieShareChart m_share;        // 核反应贡献比例（DD / DT / D3He）
  LineChart m_fusionPower;      // 聚变功率折线 (W)
  LineChart m_pressure;         // 压强折线（仅展开显示，不进悬浮预览）
  LineChart m_deutFlowChart;  // 氘流率折线
  LineChart m_tempChart;      // 温度折线
  LineChart m_fusionRate;     // 聚变放能率折线 = 实际放能 / 输入氘理论放能上限（%）
  slider    m_equilTemp;      // 平衡温度拖动条（唯一可拖动的条；范围见 FusionEngine::EQUIL_TEMP_*）
  float     m_equilTempVal   = 20.f;    // 当前设定值 (keV)
  bool      m_equilTempDirty = false;   // 有变更待 GameUI 取走
  PropulsionSchematic m_schematic;      // 运动学栏位：推进系统流程示意
  // 数字行（TIME / dV）：每行一对独立对象。标签是常量 ⇒ 命中内容缓存；
  // 若两行共用一个对象，标签每帧互相覆盖，等于每帧把两行都重排一遍。
  struct NumberRow { TextRender label; TextRender value; };
  static constexpr int kNumberRows = 2;
  NumberRow m_numRows[kNumberRows];
  TextRender m_tabText;

  // 反应堆模式列：REACTOR 栏位预览/展开时画在折线图右侧；命令先入本地队列，GameUI 再并入总队列
  ReactorTelegraphControl m_mode;
  CommandQueue           m_modeQueue;

  // 状态
  Tab m_hover = Tab::None;
  Tab m_expanded = Tab::None;

  // 本帧缓存（bind 写、render 读）
  float m_burnTime_s = 0.f;  bool m_burnValid = false;
  float m_deltaV_mps = 0.f;  bool m_deltaVValid = false;

  float m_tabX, m_topY;
};

// ============================================================
// GameUI — HUD 顶层编排
// ============================================================

class GameUI {
public:
  GameUI();

  void update(float deltaTime, const TelemetrySnapshot &snap);
  void render(sf::RenderWindow &window);
  void updateHover(const sf::RenderWindow &window);  // 随指针更新悬停态（绘制前调用）
  bool hidesCrosshairReadout() const;                 // 指针悬停在展开态左上/左下卡片上时隐藏快捷读数
  void renderFps(sf::RenderWindow &window);          // 帧率 + 可开关的调试统计条（F3）
  bool handleEvent(const sf::Event &event, const sf::RenderWindow &window);

  void layoutForWindow(const sf::RenderWindow &window);

  void setFPS(float fps);
  void setStats(const char *stats);   // 单行调试统计（导弹数 / 分段耗时），屏幕顶部细条
  void toggleStats() { m_statsVisible = !m_statsVisible; }
  bool statsVisible() const { return m_statsVisible; }

  CommandQueue &getCommandQueue() { return m_cmdQueue; }

private:
  void refreshWindowBases(); // 按窗口尺寸/内容重算各窗口内容基区
  void anchorStats();        // 统计条左对齐到屏幕左边距
  bool armamentHidden() const;   // 左上卡片完全展开且会盖到左下卡片时让位

  CommandQueue m_cmdQueue;

  // 每个信息分组一个可拖拽窗口
  std::unique_ptr<HudWindow> m_reactorKinWin; // 左上：反应堆/运动学（合并栏位面板）

  // 底部居中：PROPULSION 卡片（油门 / 加力两行）
  DualBarGauge m_gauge;
  float m_pwrVal = 100.f, m_abVal = 0.f;   // 本帧值（bind 写、render 读）

  // 左下：ARMAMENT 卡片（斜发/垂发/水平/主炮/近防 + 全局模式；展开左上卡片时让位）
  TerminalHud m_termHud;

  TextRender m_fpsText;
  TextRender m_statsText;       // 顶部调试统计条（单行）
  bool       m_statsVisible = true;   // F3 开关
  sf::Vector2u m_winSize{0, 0};

  ReactorKinematicsPanel *m_tabPanelObs = nullptr; // 转发内容事件 / 查 contentHeight() / 取模式命令
};
