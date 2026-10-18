#pragma once
#include <SFML/Graphics.hpp>
#include <functional>
#include "Widget.h"
#include "MenuList.h"
#include "../levels/LevelResult.h"

// ============================================================
// LevelEndPanel — 关卡结算面板（2026-10 单色重做）
// ============================================================
// 全屏压暗 + 居中结果卡：
//   MISSION FAILED / LEVEL COMPLETE + 用时
//   PLAYER / ENEMY 两列统计（甲片 / 模块 / 发射 / 导弹）
//   底部 RETURN TO MENU
// 动画：整卡从下方滑入 24px 并淡入（0.45s）。
// 坐标 = 窗口像素（UI view）。
// ============================================================
class LevelEndPanel {
public:
    LevelEndPanel();

    void layoutForWindow(const sf::RenderWindow& window);
    void show(const Levels::LevelResult& result, bool playerLost);   // 触发显示 + 重置动画
    void update(float dt);
    void render(sf::RenderWindow& window);
    void handleEvent(const sf::Event& event, const sf::RenderWindow& window);

    bool active() const { return m_active; }

    void setOnReturnToMenu(std::function<void()> cb) { m_onReturnToMenu = std::move(cb); }

private:
    void fillStats(const Levels::LevelResult& result);
    void drawCard(sf::RenderWindow& window);

    sf::RectangleShape m_overlay;
    sf::FloatRect m_cardRect;
    float m_colX[2]{0.f, 0.f};       // 两列标签左缘
    float m_valRight[2]{0.f, 0.f};   // 两列数值右缘
    float m_timeRight = 0.f;         // 用时右缘

    TextRender m_title;
    TextRender m_time;
    TextRender m_status;      // 小标：RESULT / ELAPSED
    TextRender m_colTitle[2]; // PLAYER / ENEMY
    TextRender m_rowLabel[2][4];
    TextRender m_rowValue[2][4];

    MenuList m_menu;          // 单行 RETURN TO MENU

    std::function<void()> m_onReturnToMenu;

    bool  m_active = false;
    bool  m_win = true;
    float m_introT = 0.f;
};
