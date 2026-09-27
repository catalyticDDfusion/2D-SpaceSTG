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
// 左上角：运动学消耗品 + 反应堆参数 Instrument
// ============================================================
// 内容：水/氘储量（滑条）、对数 水/氘质量流率、对数 合质量流率、
//       对数 反应堆实际功率、对数 反应堆压强、反应堆温度。
// 左半侧为固定布局（不做动态适配），自上而下堆叠。
// ============================================================

class ReactorParamsInstrument : public Instrument {
public:
  ReactorParamsInstrument(float x, float y);
  void bind(const TelemetrySnapshot &snap) override;
  void render(sf::RenderWindow &window) override;

private:
  // 储量（线性滑条，0..100%）
  slider m_h2oSlider, m_deutSlider;
  float m_h2oVal = 0.f, m_deutVal = 0.f;
  float m_h2oRaw_kg = 0.f, m_deutRaw_kg = 0.f;
  // 对数条：水/氘/合流率、功率、压强、排气速度
  LogBar m_waterFlow, m_deutFlow, m_massFlow;
  LogBar m_power, m_pressure, m_exhaustVel_mps;
  // 反应堆温度：线性条 (0..40 keV)，无数值读数，过载变红
  slider m_kevSlider;
  float m_tempKeV = 0.f;
  // LogBar 输入缓存（bind 写入，render 读取）——功率/压强转基本单位(W/Pa)，Prefix 自动换档
  float m_waterFlow_kgs = 0.f, m_deutFlow_kgs = 0.f, m_massFlow_kgs = 0.f;
  float m_power_W = 0.f, m_pressure_Pa = 0.f;
  float m_exhaustVel = 0.f;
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
  std::unique_ptr<HudWindow> m_reactorWin; // 左上：反应堆/消耗品
  std::unique_ptr<HudWindow> m_controlWin; // 左下：运动学滑条
  std::unique_ptr<HudWindow> m_weaponsWin; // 右上：弹药 + 反应堆按钮
  // 左侧第二块：反应堆压强折线图（新组件的验收挂载点）
  std::unique_ptr<HudWindow> m_chartWin;
  // 左侧第三块：聚变份额图（DD / DT / D3He 三反应功率占比）
  std::unique_ptr<HudWindow> m_shareWin;

  // 主炮弹种切换按钮（点一下 → UICommandType::GunAmmoNext → 切到下一个有弹的槽）。
  // ★ 屏幕锚定、不进信息框（与车钟同款）：框内点击会与拖拽抢事件（HudWindow 不收 CommandQueue）。
  //   位置由 refreshWindowBases 跟着弹药行数走，初始贴在主炮弹药行下方。
  Button m_gunAmmoBtn;

  // 导弹选型切换按钮（点一下 → UICommandType::MissileAmmoNext → 候选序上换下一个有弹的弹种）。
  // 与主炮弹种按钮同款排布，紧贴在它下方。
  Button m_missileAmmoBtn;

  TextRender m_fpsText;
  sf::Vector2u m_winSize{0, 0};

  std::unique_ptr<ReactorParamsInstrument> m_reactorParams;
  std::unique_ptr<SliderBankInstrument> m_sliderBank;
  std::unique_ptr<AmmoPanel> m_ammoPanel;
  std::unique_ptr<ReactorTelegraphControl>
      m_reactorTelegraph;         // 右上：反应堆车钟
  AmmoPanel *m_ammoObs = nullptr; // 观察指针：对象 move 进 Panel 后仍可查行数
  LineChart *m_pressureObs = nullptr; // 同上：move 后仍可查 contentHeight()
  PieShareChart *m_shareObs = nullptr; // 同上：份额图重算基区高度
};
