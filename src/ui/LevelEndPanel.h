#pragma once
#include <SFML/Graphics.hpp>
#include <functional>
#include "Widget.h"
#include "../levels/LevelResult.h"

// ============================================================
// LevelEndPanel — 关卡结算面板（右下角大斜切 + 分层文字 + 飞入）
// ============================================================
// 视觉：右下角沿两条屏幕边做【大胆的大斜切】楔形（双层描边），
//       结算文字按「标题 / 用时 / 玩家 / 敌方」分层排布，字号与间距形成节奏。
// 动画：整块面板（楔形 + 文字）从右下屏幕外，沿斜切方向斜向飞入（0.5s 缓出）。
//
// 使用：layoutForWindow → show(result, lost) → 每帧 update(dt) / render(window)。
// 坐标 = 窗口像素（UI view）。
// ============================================================

class LevelEndPanel {
public:
    LevelEndPanel();

    void layoutForWindow(const sf::RenderWindow& window);
    void show(const Levels::LevelResult& result, bool playerLost);   // 触发显示 + 重置飞入
    void update(float dt);                                           // 推进飞入动画
    void render(sf::RenderWindow& window);
    void handleEvent(const sf::Event& event, const sf::RenderWindow& window);

    bool active() const { return m_active; }

    // Return to Menu 回调（点击斜切选项时触发）
    void setOnReturnToMenu(std::function<void()> cb) { m_onReturnToMenu = std::move(cb); }

private:
    float introEase(float t) const;              // 0→1 缓出
    sf::Vector2f introOffset(float t) const;     // 给定进度的飞入位移

    // 全屏发灰遮罩（与暂停共用配色，不参与飞入）
    sf::RectangleShape m_overlay;

    // 楔形（右下角）：外层描边 + 内层主体；存基础顶点，render 时加飞入偏移
    sf::ConvexShape m_wedgeOuter;
    sf::ConvexShape m_wedgeInner;
    sf::Vector2f m_outerPts[4];   // 矩形四点（窗口裁切成三角形）
    sf::Vector2f m_innerPts[4];

    // 文字（分层）
    TextRender m_title;         // LEVEL COMPLETE / MISSION FAILED
    TextRender m_time;          // 用时
    TextRender m_playerTitle;   // PLAYER
    TextRender m_playerBody;    // 玩家统计
    TextRender m_enemyTitle;    // ENEMY
    TextRender m_enemyBody;     // 敌方统计
    sf::Vector2f m_titlePos, m_timePos;
    sf::Vector2f m_playerTitlePos, m_playerBodyPos;
    sf::Vector2f m_enemyTitlePos, m_enemyBodyPos;

    // Return to Menu 选项（斜切文字，与暂停同款；需旋转 → 用 sf::Text）
    sf::Text m_returnText;
    sf::Vector2f m_returnPos{0.f, 0.f};
    float m_returnAngleDeg = 0.f;
    std::function<void()> m_onReturnToMenu;

    bool  m_active = false;
    float m_introT      = 0.f;   // 外层（底层）飞入进度 —— 更快
    float m_introTInner = 0.f;   // 内层 + 文字飞入进度 —— 慢
    sf::Vector2f m_winSize{0.f, 0.f};
    sf::Vector2f m_introDir{0.70711f, 0.70711f};     // 飞入方向（右下）
    float m_introDist = 0.f;                          // 飞入距离
};
