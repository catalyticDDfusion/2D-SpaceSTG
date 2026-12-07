#pragma once
#include "HudWindow.h"
#include "LineChart.h"
#include "PieShareChart.h"
#include "ReactorTelegraph.h"
#include "Widget.h"
#include "DualBarGauge.h"      // 底部：功率/加力 双横条仪表（一个组件、两根条）
#include "AmmoSelectWidget.h"   // 右下：弹种切换 + 备弹显示（独立组件）
#include "RailAmmoWidget.h"     // 左侧中部：倾斜发射器弹药格
#include "GunAmmoWidget.h"      // 斜发下方：主炮弹种竖条
#include "MissileQueueWidget.h" // 右侧：水平发射管待发队列（视觉测试）
#include "../contract/CommandQueue.h"
#include "core/Instrument.h"
#include "core/Panel.h"
#include "../contract/TelemetrySnapshot.h"
#include <SFML/Graphics.hpp>
#include <memory>
#include <vector>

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
  bool reactorOpen() const { return m_expanded == Tab::Reactor; }
  bool reactorHovered() const { return m_hover == Tab::Reactor; }
  bool takeEquilTempRequest(float& keV);
  CommandQueue& modeQueue() { return m_modeQueue; }

private:
  enum class Tab { None, Reactor, Kinematics };
  Tab tabAt(const sf::Vector2f &mouse) const;
  void drawTab(sf::RenderWindow &window, Tab tab, int index);   // index: 0 = 左，1 = 右
  void drawNumber(sf::RenderWindow &window, float y, const char *label,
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
  slider m_h2o, m_deut;       // 剩余水 / 氘余量
  LogBar m_veBar;             // 排气速度
  LogBar m_waterFlow, m_flow; // 水流率 / 合质量流率
  LogBar m_deutFlow;          // 氘流率（运动学栏位仍用对数条；反应堆栏位已改折线）
  TextRender m_numLabel, m_numValue;
  TextRender m_tabText;

  // 反应堆模式列：REACTOR 栏位展开时画在折线图右侧；命令先入本地队列，GameUI 再并入总队列
  ReactorTelegraphControl m_mode;
  CommandQueue           m_modeQueue;

  // 状态
  Tab m_hover = Tab::None;
  Tab m_expanded = Tab::None;

  // 本帧缓存（bind 写、render 读）
  float m_h2oVal = 0.f, m_deutVal = 0.f, m_h2oKg = 0.f, m_deutKg = 0.f;
  float m_waterFlow_kgs = 0.f, m_deutFlow_kgs = 0.f, m_flow_kgs = 0.f;
  float m_ve = 0.f;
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
  bool handleEvent(const sf::Event &event, const sf::RenderWindow &window);

  void layoutForWindow(const sf::RenderWindow &window);

  void setFPS(float fps);

  CommandQueue &getCommandQueue() { return m_cmdQueue; }

private:
  void refreshWindowBases(); // 按窗口尺寸/内容重算各窗口内容基区
  void refreshAmmoSelect(const TelemetrySnapshot &snap); // 快照 → 弹种面板数据
  void updateRailAmmo(const TelemetrySnapshot &snap);    // 倾斜发射器弹药格数据
  void renderRailAmmo(sf::RenderWindow &window);         // 左侧中部锚定 + 绘制
  void updateGunAmmo(const TelemetrySnapshot &snap);     // 主炮弹种竖条数据
  void renderGunAmmo(sf::RenderWindow &window);          // 斜发下方锚定 + 绘制

  CommandQueue m_cmdQueue;

  // 每个信息分组一个可拖拽窗口
  std::unique_ptr<HudWindow> m_reactorKinWin; // 左上：反应堆/运动学（合并栏位面板）

  // 底部：功率 / 加力 双横条仪表（左加力、右功率；条内百分比、条下作用名）
  DualBarGauge m_gauge;
  float m_pwrVal = 100.f, m_abVal = 0.f;   // 本帧值（bind 写、render 读）

  // 右下：弹种切换 + 备弹显示（独立组件；屏幕锚定，不进信息框）
  AmmoSelectWidget m_ammoSelect;

  // 左侧中部：倾斜发射器弹药格（纯视觉，只取第一个发射架）
  RailAmmoWidget m_railAmmo;
  // 斜发前端下方：主炮弹种竖条（前端测试）
  GunAmmoWidget m_gunAmmo;

  // 右侧：水平发射管待发队列（视觉测试位置，不最终定稿）
  MissileQueueWidget m_missileQueue;

  TextRender m_fpsText;
  sf::Vector2u m_winSize{0, 0};

  ReactorKinematicsPanel *m_tabPanelObs = nullptr; // 转发内容事件 / 查 contentHeight() / 取模式命令
};
