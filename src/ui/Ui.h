#pragma once
#include <SFML/Graphics.hpp>
#include <vector>
#include <memory>
#include <cstdio>
#include "Widget.h"
#include "core/TelemetrySnapshot.h"
#include "core/CommandQueue.h"
#include "core/Panel.h"
#include "core/Instrument.h"
#include "core/Control.h"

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
    void bind(const TelemetrySnapshot& snap) override;
    void render(sf::RenderWindow& window) override;

private:
    // 储量（线性滑条，0..100%）
    slider   m_h2oSlider, m_deutSlider;
    float    m_h2oVal = 0.f, m_deutVal = 0.f;
    float    m_h2oRaw_kg = 0.f, m_deutRaw_kg = 0.f;
    // 对数条：水/氘/合流率、功率、压强
    LogBar   m_waterFlow, m_deutFlow, m_massFlow;
    LogBar   m_power, m_pressure, m_exhaustVel_mps;
    // 反应堆温度：线性条 (0..40 keV)，无数值读数，过载变红
    slider   m_kevSlider;
    float    m_tempKeV = 0.f;
    // LogBar 输入缓存（bind 写入，render 读取）——功率/压强转基本单位(W/Pa)，Prefix 自动换档
    float    m_waterFlow_kgs = 0.f, m_deutFlow_kgs = 0.f, m_massFlow_kgs = 0.f;
    float    m_power_W = 0.f, m_pressure_Pa = 0.f;
    float    m_exhaustVel = 0.f;
};

// ============================================================
// 读值滑条组 Instrument (只显示)
// ============================================================

class SliderBankInstrument : public Instrument {
public:
    SliderBankInstrument();
    void bind(const TelemetrySnapshot& snap) override;
    void render(sf::RenderWindow& window) override;
    void layoutForWindow(const sf::RenderWindow& window) override;

private:
    slider m_pwrSlider, m_abSlider, m_accelSlider;
    float m_pwrVal = 100.f, m_abVal = 0.f, m_accelVal = 0.f;
    bool     m_overloading = false;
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
    void bind(const TelemetrySnapshot& snap) override;
    void render(sf::RenderWindow& window) override;
    void layoutForWindow(const sf::RenderWindow& window) override;

private:
    struct Row {
        std::unique_ptr<slider> bar;   // 完整线性滑条：内置 label(标题) + 当前值(余量)
        float ammoVal = 0.f;           // 当前余量（每帧更新，render 用）
    };

    void addRow(const char* label, float ammo, float cap, bool alive);

    std::vector<std::unique_ptr<Row>> m_rows;
    float m_x = 0.f, m_y = 0.f;
    int   m_type = 0;                     // 滑条排版：0默认 / 1小一号
};

// ============================================================
// 反应堆按钮组 Control
// ============================================================

class ReactorButtonControl : public UIControl {
public:
    // 位置完全由 layoutForWindow 右锚定决定，构造无参数。
    ReactorButtonControl();
    void handleEvent(const sf::Event& event, const sf::RenderWindow& window,
                     CommandQueue& cmdQueue) override;
    void render(sf::RenderWindow& window) override;
    void layoutForWindow(const sf::RenderWindow& window) override;

private:
    Button m_btnStartup, m_btnStandby, m_btnCombat, m_btnShutdown, m_btnDepress;
    CommandQueue* m_queue = nullptr;
};

// ============================================================
// GameUI — HUD 顶层编排
// ============================================================

class GameUI {
public:
    GameUI();

    void update(const TelemetrySnapshot& snap);
    void render(sf::RenderWindow& window);
    void handleEvent(const sf::Event& event, const sf::RenderWindow& window);

    /// 窗口尺寸变化时四角锚定重排所有 UI 元素（Resized 事件 + 初次构造后调用）
    void layoutForWindow(const sf::RenderWindow& window);

    /// 设置帧率显示（前端渲染用）
    void setFPS(float fps);

    CommandQueue& getCommandQueue() { return m_cmdQueue; }

private:
    CommandQueue m_cmdQueue;

    Panel m_leftPanel;
    Panel m_sliderPanel;
    Panel m_rightPanel;

    TextRender m_fpsText;

    std::unique_ptr<ReactorParamsInstrument> m_reactorParams;
    std::unique_ptr<SliderBankInstrument>    m_sliderBank;
    std::unique_ptr<AmmoPanel>               m_ammoPanel;
    std::unique_ptr<ReactorButtonControl>    m_reactorButtons;
};
