#pragma once
#include <SFML/Graphics.hpp>
#include <string>
#include "Widget.h"   // TextRender

// ============================================================
// MissileQueueWidget — 水平发射管待发队列指示器（纯视觉）
// ============================================================
// 两排图标：上 = 拦截弹，下 = 反舰弹；每排窗口最多 CAPACITY 格，左端 = 队首。
// 队列变短 → 剩余图标从右向左补位滑动；横线下方显示两队列待发数。
// ============================================================
class MissileQueueWidget {
public:
    MissileQueueWidget();

    // pending* = 队列长度（每条 = 1 发）；launchCapable = 发射管是否还能发射（false → 整体变灰）
    void update(float dt, int interceptorPending, int asmPending, bool launchCapable);
    void layoutForWindow(const sf::Vector2u& windowSize);
    void render(sf::RenderWindow& window);

private:
    struct Row {
        int   pending = 0;    // 本帧队列长度
        float shiftPx = 0.f;  // 剩余补位位移（>0 = 图标仍偏右）
        float startPx = 0.f;  // 本次滑动起点位移
        float elapsed = 0.f;  // 本次滑动已用时
        bool  sliding = false;
    };

    void advance(Row& row, int pending, float dt);
    void drawRow(sf::RenderWindow& window, const Row& row, float centerY,
                 const char* icon, sf::Color color) const;

    Row  m_interceptor;
    Row  m_asm;
    bool m_capable = true;

    float m_iconLeft      = 0.f;  // 首格图标左缘 x
    float m_interceptorY  = 0.f;  // 拦截弹排中心 y
    float m_asmY          = 0.f;  // 反舰弹排中心 y
    float m_lineY         = 0.f;  // 横线 y
    float m_width         = 0.f;  // 横线长度（= 整块窗口宽）

    TextRender  m_text;
    std::string m_textCache;
};
