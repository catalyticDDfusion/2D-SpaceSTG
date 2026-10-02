#pragma once
#include "HudWindow.h"
#include "LineChart.h"
#include "PieShareChart.h"
#include "ReactorTelegraph.h"
#include "Widget.h"
#include "AmmoSelectWidget.h"   // 右下：弹种切换 + 备弹显示（独立组件）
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
// 显示优先级：① 有展开 → 只画该栏全部（压制其他栏的悬浮预览）；② 无展开且悬浮 → 画该栏预览；③ 不画。
// 点击：未展开→展开；已展开→收起（鼠标仍在其上 ⇒ 落回②）。
// 内容事件由 HudWindow 转发（见 setContentEventSink），坐标为内容坐标。
// ============================================================

class ReactorKinematicsPanel : public Instrument {
public:
  ReactorKinematicsPanel(float tabX, float topY);
  void bind(const TelemetrySnapshot &snap) override;
  void render(sf::RenderWindow &window) override;
  /// HudWindow 内容事件转发入口：mouse = 内容坐标。返回 true = 已消费。
  bool handleContentEvent(const sf::Event &event, sf::Vector2f mouse);
  /// 当前状态下内容区所需高度（供窗口内容基区尺寸）
  float contentHeight() const;
  /// 是否已「点开」反应堆栏位（= 进入页面）。右上角车钟与它联动显示。
  bool reactorOpen() const { return m_expanded == Tab::Reactor; }
  /// 是否悬浮在反应堆栏位上（只出预览、未点开）。车钟【同样】联动显示。
  bool reactorHovered() const { return m_hover == Tab::Reactor; }
  /// 反应堆平衡温度（可拖动条）：有变更则【取出一次】并清脏（供 GameUI 转发成命令）
  bool takeEquilTempRequest(float& keV);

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
  // ── 运动学栏位 ──
  slider m_h2o, m_deut;       // 剩余水 / 氘余量
  LogBar m_veBar;             // 排气速度
  LogBar m_waterFlow, m_flow; // 水流率 / 合质量流率
  LogBar m_deutFlow;          // 氘流率（运动学栏位仍用对数条；反应堆栏位已改折线）
  // ── 纯数字行（非滑动条）──
  TextRender m_numLabel, m_numValue;
  // ── 栏位项（无底色，纯文字）──
  TextRender m_tabText;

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
  /// 返回 true = 被 UI 消费（调用方据此跳过低优先级世界交互）
  bool handleEvent(const sf::Event &event, const sf::RenderWindow &window);

  /// 窗口尺寸变化时四角锚定重排所有 UI 元素（Resized 事件 + 初次构造后调用）
  void layoutForWindow(const sf::RenderWindow &window);

  /// 设置帧率显示（前端渲染用）
  void setFPS(float fps);

  CommandQueue &getCommandQueue() { return m_cmdQueue; }

private:
  void refreshWindowBases(); // 按窗口尺寸/内容重算各窗口内容基区
  void refreshAmmoSelect(const TelemetrySnapshot &snap); // 快照 → 弹种面板数据

  CommandQueue m_cmdQueue;

  // 每个信息分组一个可拖拽窗口
  std::unique_ptr<HudWindow> m_reactorKinWin; // 左上：反应堆/运动学（合并栏位面板）

  // 左下：竖版滑条（直接画在主画布上，不套信息框 —— 无需锁定/拖动/折叠）
  VSlider m_pwrSlider, m_abSlider;
  float m_pwrVal = 100.f, m_abVal = 0.f;   // 本帧值（bind 写、render 读）

  // 右下：弹种切换 + 备弹显示（独立组件；屏幕锚定，不进信息框）
  AmmoSelectWidget m_ammoSelect;

  TextRender m_fpsText;
  sf::Vector2u m_winSize{0, 0};

  std::unique_ptr<ReactorTelegraphControl>
      m_reactorTelegraph;                          // 右上：反应堆车钟
  ReactorKinematicsPanel *m_tabPanelObs = nullptr; // 同上：转发内容事件 / 查 contentHeight()
  bool m_telegraphVisible = false;                 // 车钟本帧是否可见（由 update 定）
};
