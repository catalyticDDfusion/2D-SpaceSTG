#pragma once
#include "HudWindow.h"
#include "LineChart.h"
#include "PieShareChart.h"
#include "ReactorTelegraph.h"
#include "Widget.h"
#include "../contract/CommandQueue.h"
#include "core/Control.h"
#include "core/Instrument.h"
#include "core/Panel.h"
#include "../contract/TelemetrySnapshot.h"
#include <SFML/Graphics.hpp>
#include <cstdio>
#include <memory>
#include <vector>

// ============================================================
// 具体 Instrument 实现
// ============================================================

// ============================================================
// 左上角：合并栏位面板（反应堆 / 运动学）
// ============================================================
// 左侧一列为两个栏位项，右侧一列为当前栏位内容（纵向堆叠）。
// 状态机（优先级从高到低）：
//   ① 某栏位已展开 → 只显示该栏位的【全部】参数（其余栏位的悬浮预览被压制）
//   ② 无展开、鼠标悬停某栏位 → 显示该栏的【部分】参数（预览）
//   ③ 其余 → 不显示
// 点击栏位：未展开 → 展开；已展开 → 收起（鼠标仍在其上，自然落回规则②）。
// 内容事件由 HudWindow 转发（见 HudWindow::setContentEventSink），坐标为内容坐标。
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

private:
  enum class Tab { None, Reactor, Kinematics };
  Tab tabAt(const sf::Vector2f &mouse) const;
  void drawTab(sf::RenderWindow &window, Tab tab, float y);
  void drawNumber(sf::RenderWindow &window, float y, const char *label,
                  const std::string &value);

  // ── 反应堆栏位 ──
  PieShareChart m_share;      // 核反应贡献比例（DD / DT / D3He）
  LineChart m_pressure;       // 压强折线
  LogBar m_deutFlow;          // 氘流率（两栏共用一份实例：同一帧只显示一个栏位）
  slider m_temp;              // 温度
  // ── 运动学栏位 ──
  slider m_h2o, m_deut;       // 剩余水 / 氘余量
  LogBar m_veBar;             // 排气速度
  LogBar m_waterFlow, m_flow; // 水流率 / 合质量流率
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
  float m_ve = 0.f, m_tempKeV = 0.f;
  float m_burnTime_s = 0.f;  bool m_burnValid = false;
  float m_deltaV_mps = 0.f;  bool m_deltaVValid = false;

  float m_tabX, m_topY;
};

// ============================================================
// 读值滑条组 Instrument (只显示)
// ============================================================

class SliderBankInstrument : public Instrument {
public:
  SliderBankInstrument();
  void bind(const TelemetrySnapshot &snap) override;
  void render(sf::RenderWindow &window) override;
  void layoutForWindow(const sf::RenderWindow &window) override;

private:
  slider m_pwrSlider, m_abSlider, m_accelSlider;
  float m_pwrVal = 100.f, m_abVal = 0.f, m_accelVal = 0.f;
  bool m_overloading = false;
};

// ============================================================
// 弹药面板 Instrument (动态)
// ============================================================
// 多炮塔 + 多弹型自适应：行数由快照 vector 大小驱动（主炮+CIWS+导弹逐型）。
// 每行 = 一个完整 slider（内置 label 标题 + 当前值余量 + 上下限），
//        只在行数变化时重建（生成时动态），此后每帧仅刷新余量数值。
// ============================================================

class AmmoPanel : public Instrument {
public:
  // type: 传给内部滑条 0=线性 / 1=指数（由调用方决定弹药条尺度）
  // y 为顶部锚定；x 由 layoutForWindow 右锚定重排，构造不传。
  AmmoPanel(float y, int type);
  void bind(const TelemetrySnapshot &snap) override;
  void render(sf::RenderWindow &window) override;
  void layoutForWindow(const sf::RenderWindow &window) override;
  int rowCount() const { return static_cast<int>(m_rows.size()); }

private:
  struct Row {
    std::unique_ptr<slider>
        bar;             // 完整线性滑条：内置 label(标题) + 当前值(余量)
    float ammoVal = 0.f; // 当前余量（每帧更新，render 用）
  };

  void addRow(const char *label, float ammo, float cap, bool alive);

  std::vector<std::unique_ptr<Row>> m_rows;
  float m_x = 0.f, m_y = 0.f;
  int m_type = 0; // 滑条排版：0默认 / 1小一号
};

// ============================================================
// GameUI — HUD 顶层编排
// ============================================================

class GameUI {
public:
  GameUI();

  void update(float deltaTime, const TelemetrySnapshot &snap);
  void render(sf::RenderWindow &window);
  void handleEvent(const sf::Event &event, const sf::RenderWindow &window);

  /// 窗口尺寸变化时四角锚定重排所有 UI 元素（Resized 事件 + 初次构造后调用）
  void layoutForWindow(const sf::RenderWindow &window);

  /// 设置帧率显示（前端渲染用）
  void setFPS(float fps);

  CommandQueue &getCommandQueue() { return m_cmdQueue; }

private:
  void refreshWindowBases(); // 按窗口尺寸/内容重算各窗口内容基区
  void refreshGunAmmoBtn(const TelemetrySnapshot &snap); // 按钮标签 = 当前主炮弹种名
  void refreshMissileAmmoBtn(const TelemetrySnapshot &snap); // 按钮标签 = 当前对舰选型弹种名

  CommandQueue m_cmdQueue;

  // 每个信息分组一个可拖拽窗口
  std::unique_ptr<HudWindow> m_reactorKinWin; // 左上：反应堆/运动学（合并栏位面板）
  std::unique_ptr<HudWindow> m_controlWin;    // 左下：运动学滑条
  std::unique_ptr<HudWindow> m_weaponsWin;    // 右上：弹药 + 反应堆按钮

  // 主炮弹种切换按钮（点一下 → UICommandType::GunAmmoNext → 切到下一个有弹的槽）。
  // ★ 屏幕锚定、不进信息框（与车钟同款）：框内点击会与拖拽抢事件（HudWindow 不收 CommandQueue）。
  //   位置由 refreshWindowBases 跟着弹药行数走，初始贴在主炮弹药行下方。
  Button m_gunAmmoBtn;

  // 导弹选型切换按钮（点一下 → UICommandType::MissileAmmoNext → 候选序上换下一个有弹的弹种）。
  // 与主炮弹种按钮同款排布，紧贴在它下方。
  Button m_missileAmmoBtn;

  TextRender m_fpsText;
  sf::Vector2u m_winSize{0, 0};

  std::unique_ptr<SliderBankInstrument> m_sliderBank;
  std::unique_ptr<AmmoPanel> m_ammoPanel;
  std::unique_ptr<ReactorTelegraphControl>
      m_reactorTelegraph;         // 右上：反应堆车钟
  AmmoPanel *m_ammoObs = nullptr; // 观察指针：对象 move 进 Panel 后仍可查行数
  ReactorKinematicsPanel *m_tabPanelObs = nullptr; // 同上：转发内容事件 / 查 contentHeight()
};
