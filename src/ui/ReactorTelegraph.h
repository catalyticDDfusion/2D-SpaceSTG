#pragma once
#include <SFML/Graphics.hpp>
#include "core/Control.h"
#include "../contract/TelemetrySnapshot.h"
#include "Widget.h"

// ============================================================
// ReactorTelegraphControl — 反应堆档位表（2026-10 由扇弧改为竖表）
// ============================================================
// 右上角：REACTOR MODE 小标 + 四行右对齐档位；点击行向 CommandQueue 发命令。
// 显示实际档（遥测）与目标档（UI 下过的令）的差异：实心方块 = 实际，空心 = 目标。
// 因同时具备 Control（写命令）与 Instrument（读遥测）职责，额外提供 bind。
// ============================================================
class ReactorTelegraphControl : public UIControl {
public:
    ReactorTelegraphControl();

    void bind(const TelemetrySnapshot& snap);      // 读遥测实际档位
    void update(float dt);                          // 悬停/高亮缓动

    bool handleEvent(const sf::Event& event, const sf::RenderWindow& window,
                     CommandQueue& cmdQueue) override;
    void render(sf::RenderWindow& window) override;
    void layoutForWindow(const sf::RenderWindow& window) override;

private:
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
