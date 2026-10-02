#pragma once
#include <SFML/Graphics.hpp>
#include "CommonLayout.h"   // 跨页共用色（PLAYER_BLUE）

// ============================================================
// LevelEndLayout — 关卡结算面板布局 / 配色（右下角大斜切 + 分层文字）
// ============================================================
// 与 PauseLayout.h 同构：几何 + 配色都在此，改样式不碰 LevelEndPanel.cpp。
// 全屏发灰遮罩复用 PauseLayout::OVERLAY（暂停/结算同款）。
// ============================================================
namespace LevelEndLayout {

// ── 斜切（大胆：切掉大半屏）──
constexpr float CUT_X_FRAC = 0.66f;  // 沿底边切长 = 窗口宽 × 此值
constexpr float CUT_Y_FRAC = 0.78f;  // 沿右边切长 = 窗口高 × 此值
constexpr float LAYER_INSET = 30.f;  // 内层相对外层的内缩（形成分层描边）

// ── 飞入动画（双层速度差：底层快、上层慢）──
constexpr float INTRO_SECONDS_OUTER = 0.1f; // 外层（底层）
constexpr float INTRO_SECONDS_INNER = 0.4f; // 内层 + 文字

// ── Return to Menu 选项（斜切文字，与暂停同款）──
constexpr unsigned RETURN_SIZE = 34;   // 与暂停选项同字号
constexpr float    RETURN_INSET = 140.f; // 斜边中点向内部偏移
constexpr float    RETURN_HIT_R = 120.f; // 点击命中半径

// ── 文字层级（字号 + 间距 = 排版节奏）──
constexpr unsigned TITLE_SIZE = 52; // 主标题
constexpr unsigned TIME_SIZE = 30;  // 用时
constexpr unsigned GROUP_SIZE = 26; // 分组标题
constexpr unsigned DATA_SIZE = 20;  // 数据行
constexpr float TITLE_TO_TIME = 64.f;
constexpr float TIME_TO_GROUP = 64.f;
constexpr float GROUP_TO_DATA = 32.f;
constexpr float DATA_LINE_H = 26.f;
constexpr float BODY_TO_NEXT_GRP = 28.f;

// ── 配色 ──（★ 非游戏内界面：文字一律纯白，只靠 alpha 分主次）
inline const sf::Color WEDGE_OUTER(40, 44, 52, 235);   // 楔形外层（描边色）
inline const sf::Color WEDGE_INNER(66, 72, 82, 235);   // 楔形内层（主体）
inline const sf::Color TITLE_WIN(120, 255, 160, 255);  // 主标题：通关（★ 语义色，保持绿）
inline const sf::Color TITLE_LOSE(255, 110, 110, 255); // 主标题：失败（★ 语义色，保持红）
inline const sf::Color TIME_TEXT(255, 255, 255, 255);  // 用时
inline const sf::Color GROUP_TEXT(255, 255, 255, 255); // 分组标题（PLAYER / ENEMY）
inline const sf::Color DATA_TEXT(255, 255, 255, 235);  // 数据行
inline const sf::Color RETURN_TEXT(255, 255, 255, 220);// Return to Menu 选项

} // namespace LevelEndLayout
