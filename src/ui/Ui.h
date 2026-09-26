#pragma once
#include "Chart.h"
#include "HudWindow.h"
#include "ReactorTelegraph.h"
#include "WeaponSelectBox.h"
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
// ★★ 待清理（作者 27 指示：下一次推送时删除）★★
//   下面这三个类【已无人使用】—— P18 把四个表单的内容统一成"只保留动态图表"后，
//   它们就从 GameUI 的构造函数里被撤了下来（连带的 LeftColumn::FORM_REACTOR_H /
//   REACTOR_INSTR_H / FORM_PROP_H / PROP_INSTR_H 与 AMMO_ROW_GAP 也一并失效）：
//     ReactorParamsInstrument —— 原「反应堆」表单的仪表读数
//     SliderBankInstrument    —— 原「推进」表单的滑条组
//     AmmoPanel               —— 原「武器」表单的弹药面板
//   ★ 推迟原因：本次不拆分超 500 行的文件；删除它们会让 Ui.cpp 减少约 200 行
//     （顺带解掉 Ui.cpp 的超限），但按指示留到下一次推送一并做。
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
  /// 重新排布到 (x, y)：左侧栏堆叠时由 GameUI 每帧调用（构造时也走它）
  void layoutAt(float x, float y);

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
  /// 重新排布到 (x, y)：左侧栏堆叠时由 GameUI 每帧调用
  void layoutAt(float x, float y);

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
  /// 重新排布到 (x, y)：左侧栏堆叠时由 GameUI 每帧调用
  void layoutAt(float x, float y);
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

  /// 该像素是否被 HUD 的交互控件占用（右下武器框 / 右上车钟）。
  /// ★ 左键开火是【轮询】的（PlayerCmd::buildGunCmd 读 mouseLeft），UI 事件不消费输入，
  ///   故"点 UI 不该顺手开一炮"必须由外部显式询问本函数；见 PlayingState::update。
  bool capturesMouse(const sf::Vector2i &pixel) const;

private:
  void refreshWindowBases(); // 按窗口尺寸重算（本质是重排左侧栏）
  void stackLeftColumn();    // 左侧栏纵向堆叠 4 个表单，并排布各表单内容

  CommandQueue m_cmdQueue;

  // ── 左侧栏：4 个可折叠表单（需求②：全部收纳到左侧）──
  // 默认全部折叠 → 左栏只剩四条文字条，点标题栏展开。
  // 折叠动画与视口裁剪由 HudWindow 自带（见 HudWindow.h）。
  std::unique_ptr<HudWindow> m_reactorWin; // 反应堆
  std::unique_ptr<HudWindow> m_propWin;    // 推进
  std::unique_ptr<HudWindow> m_motionWin;  // 运动
  std::unique_ptr<HudWindow> m_weaponsWin; // 武器

  TextRender m_fpsText;

  // ── 准星旁读数（草图：指针附近显示当前弹种与余量）──
  // update 里由遥测填好文字，render 里贴着鼠标画；无绝对布局，故不进 layoutForWindow。
  TextRender m_cursorGunLine;      // 主炮当前弹种 + 余量百分比
  TextRender m_cursorMissileLine;  // 已选导弹弹型 + 剩余发数

  // ── 小地图两侧的竖直状况条（左 = 节流阀，右 = 反应堆）──
  // 仓库里没有竖直条控件（slider / LogBar 都是横向），故自绘：
  // 每根 = 衬底矩形 + 自底部往上长的填充矩形 + 条顶上方的标签。
  struct VertGauge {
    sf::RectangleShape bg;             // 衬底（整根）
    sf::RectangleShape fill;           // 填充（自底部起 frac × 高）
    TextRender         label;          // 条顶上方标签
    float x = 0.f, top = 0.f, h = 0.f; // 由 layoutGauges 填
    float frac = 0.f;                  // update 里由遥测填（0..1，已夹紧）
    sf::Color fillColor;               // 构造时定色（两种量配色不同）
  };
  VertGauge m_throttleGauge;  // 左：节流阀开度
  VertGauge m_reactorGauge;   // 右：反应堆温度
  void layoutGauges();        // 依 MinimapLayout 把两根条摆到圆的左右两侧
  void drawGauge(sf::RenderWindow &window, VertGauge &g);

  sf::Vector2u m_winSize{0, 0};

  // ── 表单内容（按指示只保留动态图表；所有权归各自的 Panel）──
  std::unique_ptr<ReactorTelegraphControl>
      m_reactorTelegraph;         // 右上：反应堆车钟

  // 观察指针：对象 move 进 Panel 之后，仍要按堆叠位置重新排布它
  Chart *m_reactorChart = nullptr;   // 反应堆：温度 / 压强 / 功率
  Chart *m_propChart    = nullptr;   // 推进：推力 / 油门 / 加力 / 流量
  Chart *m_motionChart  = nullptr;   // 运动：速度 / 加速度
  Chart *m_weaponsChart = nullptr;   // 武器：主炮弹药合计 / 导弹余量合计

  // 右下：武器选择框（点击直接选中弹种/槽位）。
  // ★ 屏幕锚定、不进信息框（与车钟同款）：框内点击会与拖拽抢事件（HudWindow 不收 CommandQueue）。
  std::unique_ptr<WeaponSelectBox> m_weaponBox;
};
