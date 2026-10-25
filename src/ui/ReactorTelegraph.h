#pragma once
#include <SFML/Graphics.hpp>
#include "core/Control.h"
#include "../contract/TelemetrySnapshot.h"
#include "Widget.h"

// ============================================================
// ReactorTelegraphControl — 反应堆模式列
// ============================================================
// 现在作为 ReactorKinematicsPanel 的 REACTOR 栏位内容，位于折线图右侧。
// 四行：FLANK / IDLE / STARTUP / SHUTDOWN。STARTUP 是闭循环上升过程的实际状态显示，保留。
// 实心方块 = 实际档（遥测），空心 = 目标档（UI 下过的令）。
// layoutAt 用内容坐标；handleContentEvent 收内容坐标鼠标，命令进 CommandQueue。
// 旧的 layoutForWindow/handleEvent 仍保留给 UIControl 基类，右上角锚点已不再使用。
// ============================================================
class ReactorTelegraphControl : public UIControl {
public:
    ReactorTelegraphControl();

    void bind(const TelemetrySnapshot& snap);      // 读遥测实际档位
    void update(float dt);                          // 呼吸高亮

    void layoutAt(sf::Vector2f origin);             // 内容坐标：栏位右侧
    bool handleContentEvent(const sf::Event& event, sf::Vector2f mouse,
                            CommandQueue& cmdQueue);

    bool handleEvent(const sf::Event& event, const sf::RenderWindow& window,
                     CommandQueue& cmdQueue) override;
    void render(sf::RenderWindow& window) override;
    void layoutForWindow(const sf::RenderWindow& window) override;

private:
    bool handleAt(const sf::Event& event, sf::Vector2f mouse, CommandQueue& cmdQueue);
    int  slotAtPixel(const sf::Vector2f& pixel) const;
    void drawRow(sf::RenderWindow& window, int slot);
    float rowCenterY(int slot) const;

    sf::Vector2f m_origin{0.f, 0.f};   // 面板左上角（由右上角反推）
    int  m_targetSlot = 0;
    int  m_actualSlot = 0;
    bool m_targetSet  = false;
    int  m_hover      = -1;
    float m_pulse     = 0.f;           // 实际档高亮的呼吸量（0..1）

    TextRender m_title;
    TextRender m_text;
    sf::RectangleShape m_mark;
    sf::RectangleShape m_hoverBg;
    sf::RectangleShape m_rule;
};
