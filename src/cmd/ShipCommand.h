#pragma once
#include <SFML/System/Vector2.hpp>

// ============================================================
// ShipCommand — 纯数据结构
// ============================================================
// 由 PlayerCmd 或 EnemyCmd 构建，由 ShipPlayer/ShipEnemy 执行。
// 完全不依赖 SFML 事件或游戏对象，任何输入源都能产出。
// ============================================================

struct ShipCommand {
    // ── 推进 ──
    float thrustRequest = 0.f;          // W 键: 推力启用标志 (0 或 1)
    float throttleTarget = 1.0f;        // Z/X 键: 油门目标 (0.25..4.0)
    float afterburnerTarget = 0.f;      // LShift/LCtrl: 加力目标 k (0..1.0)
    bool  shiftHeld = false;            // Shift 是否物理按下 (控制注水)
    sf::Vector2f thrustDirection;       // 推力方向 (世界坐标, 归一化)

    // ── 旋转 ──
    float turnRequest = 0.f;            // -1..1, 左/右转请求
    sf::Vector2f aimDirection;          // 船头指向目标 (世界坐标, 非归一化表示"指向这里")

    // ── 常开瞄准点（★ 仅玩家: 跟随鼠标指针, 每帧必填, 与开火解耦）──
    // 炮管据此每帧预转; 敌人/CIWS 无此通道(复用各自现成目标)。
    sf::Vector2f aimPoint;              // 世界坐标瞄准点

    // ── 主炮 ──
    struct FireGun {
        bool active = false;
        sf::Vector2f aimPoint;          // 世界坐标瞄准点
    } fireGun;

    // ── 对舰导弹（玩家 C 键触发）──
    struct LaunchASM {
        bool active = false;
    } launchASM;

    // ── 核拦截弹（玩家 V 键触发）──
    struct LaunchNuke {
        bool active = false;
    } launchNuke;

    // ── 引爆己方驾束核弹（玩家空格触发）──
    struct DetonateNuke {
        bool active = false;
    } detonateNuke;

    // ── 导弹（敌人 AI 用）──
    struct LaunchMissile {
        bool active = false;
    } launchMissile;

    // ── 反应堆 ──
    struct ReactorCmd {
        bool active = false;
        enum Mode { NONE = -1, STARTUP = 0, STANDBY, COMBAT, SHUTDOWN, DEPRESS };
        Mode mode = NONE;
    } reactor;

    // ── 雷达（未来）──
    struct RadarCmd {
        bool active = false;
        enum Mode { NONE = -1, OFF = 0, STANDBY, SEARCH, TRACK };
        Mode mode = NONE;
    } radar;

    // ── 电子战（未来）──
    struct ECMCmd {
        bool active = false;
        bool enable = false;
    } ecm;
};
