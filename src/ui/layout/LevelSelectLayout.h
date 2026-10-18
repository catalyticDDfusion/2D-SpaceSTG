#pragma once
#include <SFML/Graphics.hpp>

// ============================================================
// LevelSelectLayout — 关卡选择页布局（2026-10 单色重做）
// ============================================================
// 左侧 = 关卡索引列表（MenuList），右侧 = 任务档案卡。
// 转盘常量已废弃（RadialMenuLayout.h 仍保留，供旧控件使用）。
// ============================================================
namespace LevelSelectLayout {

constexpr float HEAD_X        = 88.f;     // 页眉左缘
constexpr float HEAD_Y_FRAC   = 0.115f;   // 标题中心 y = 窗口高 × 此值
constexpr float HEAD_SIZE     = 58;       // 标题字号
constexpr float SUB_DY        = 52.f;     // 副标相对标题中心的下移
constexpr float RULE_DY       = 80.f;     // 发丝线相对标题中心的下移
constexpr float RULE_W        = 470.f;

constexpr float LIST_X_FRAC   = 0.075f;   // 列表左缘
constexpr float LIST_Y_FRAC   = 0.345f;   // 列表首行中心 y
constexpr float LIST_W         = 430.f;
constexpr float ROW_H          = 62.f;

// ── 右侧任务档案卡 ──
constexpr float CARD_X_FRAC   = 0.52f;    // 卡片左缘 = 窗口宽 × 此值
constexpr float CARD_RIGHT_MARGIN = 96.f; // 卡片右缘距窗口右缘
constexpr float CARD_W_MAX    = 620.f;
constexpr float CARD_Y_FRAC   = 0.175f;   // 卡片上缘
constexpr float CARD_H_FRAC   = 0.64f;    // 卡片高
constexpr float CARD_PAD      = 40.f;     // 卡片内边距
constexpr unsigned CARD_LABEL_SIZE = 10;  // “MISSION FILE”
constexpr unsigned CARD_NAME_SIZE  = 40;  // 关卡名
constexpr unsigned CARD_BODY_SIZE  = 18;  // 简报正文
constexpr unsigned CARD_INDEX_SIZE = 118; // 右上角大号关卡序号
constexpr unsigned CARD_FOOT_SIZE  = 11;  // 底部操作提示

// ── 底部提示 ──
constexpr float HINT_DY = 46.f;

} // namespace LevelSelectLayout
