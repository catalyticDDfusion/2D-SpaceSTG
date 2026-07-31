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

// 单行标签仪表基类
class LabelGauge : public Instrument {
public:
    LabelGauge(const char* label, float x, float y);
    void bind(const TelemetrySnapshot& snap) override { format(snap); }
    void render(sf::RenderWindow& window) override { m_text.draw(window); }

    virtual void format(const TelemetrySnapshot& snap) = 0;

protected:
    TextRender m_text;
    const char* m_label;
};

// 推进剂仪表
class FuelGauge : public LabelGauge {
public:
    FuelGauge(float x, float y) : LabelGauge("Fuel", x, y) {}
    void format(const TelemetrySnapshot& snap) override;
};

// 聚变燃料仪表
class FusionFuelGauge : public LabelGauge {
public:
    FusionFuelGauge(float x, float y) : LabelGauge("Fusion", x, y) {}
    void format(const TelemetrySnapshot& snap) override;
};

// 推力综合信息
class ThrustInfoGauge : public LabelGauge {
public:
    ThrustInfoGauge(float x, float y) : LabelGauge("Thr", x, y) {}
    void format(const TelemetrySnapshot& snap) override;
};

// Ve 仪表
class VeGauge : public LabelGauge {
public:
    VeGauge(float x, float y) : LabelGauge("Ve", x, y) {}
    void format(const TelemetrySnapshot& snap) override;
};

// 推力值
class ThrustGauge : public LabelGauge {
public:
    ThrustGauge(float x, float y) : LabelGauge("Thrust", x, y) {}
    void format(const TelemetrySnapshot& snap) override;
};

// 加速度/速度 (debug)
class DebugGauge : public LabelGauge {
public:
    DebugGauge(float x, float y) : LabelGauge("Debug", x, y) {}
    void format(const TelemetrySnapshot& snap) override;
};

// ============================================================
// 反应堆状态面板 Instrument
// ============================================================

class ReactorStatusPanel : public Instrument {
public:
    ReactorStatusPanel(float x, float y);
    void bind(const TelemetrySnapshot& snap) override;
    void render(sf::RenderWindow& window) override;

private:
    TextRender m_modeText, m_tempText, m_fuelText;
};

// ============================================================
// 读值滑条组 Instrument (只显示)
// ============================================================

class SliderBankInstrument : public Instrument {
public:
    SliderBankInstrument();
    void bind(const TelemetrySnapshot& snap) override;
    void render(sf::RenderWindow& window) override;

private:
    slider m_pwrSlider, m_abSlider, m_accelSlider, m_h2oSlider, m_deutSlider;
    float m_pwrVal = 100.f, m_abVal = 0.f, m_accelVal = 0.f, m_h2oVal = 0.f, m_deutVal = 100.f;
};

// ============================================================
// 反应堆按钮组 Control
// ============================================================

class ReactorButtonControl : public UIControl {
public:
    ReactorButtonControl(float x0, float y);
    void handleEvent(const sf::Event& event, const sf::RenderWindow& window,
                     CommandQueue& cmdQueue) override;
    void render(sf::RenderWindow& window) override;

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

    /// 设置帧率显示（前端渲染用）
    void setFPS(float fps);

    CommandQueue& getCommandQueue() { return m_cmdQueue; }

private:
    CommandQueue m_cmdQueue;

    Panel m_leftPanel;
    Panel m_sliderPanel;
    Panel m_rightPanel;

    TextRender m_fpsText;

    std::unique_ptr<FuelGauge>            m_fuelGauge;
    std::unique_ptr<FusionFuelGauge>      m_fusionGauge;
    std::unique_ptr<ThrustInfoGauge>      m_thrustInfoGauge;
    std::unique_ptr<VeGauge>              m_veGauge;
    std::unique_ptr<ThrustGauge>          m_thrustGauge;
    std::unique_ptr<DebugGauge>           m_debugGauge;
    std::unique_ptr<SliderBankInstrument> m_sliderBank;
    std::unique_ptr<ReactorStatusPanel>   m_reactorStatus;
    std::unique_ptr<ReactorButtonControl> m_reactorButtons;
};
