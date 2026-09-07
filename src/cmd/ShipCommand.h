#pragma once
#include <SFML/System/Vector2.hpp>

// ============================================================
// ShipCommand — 纯数据结构
// ============================================================
// 由 PlayerCmd 或 EnemyCmd 构建，由 ShipPlayer/ShipEnemy 执行。
// 完全不依赖 SFML 事件或游戏对象，任何输入源都能产出。
// ============================================================

struct ShipCommand {
    // ── 推进（两舰共用结构；语义由执行层按船型决定）──
    float thrustRequest = 0.f;          // 推进开关 (0/1)：玩家=W; 敌=canThrust。量(节流)在 throttleTarget
    float throttleTarget = 1.0f;        // 节流目标。量纲按类型: 玩家 0.25..4.0(功率比,Z/X); 敌 0..1(节流, min..max 线性)
    float afterburnerTarget = 0.f;      // 加力目标 k (0..1), 玩家 LShift/LCtrl; 敌未用
    bool  shiftHeld = false;            // 玩家物理按住 Shift: 过载>10g 时 按住→乘员掉血 / 松手→泄加力。敌未用

    // ── 旋转 ──
    float turnRequest = 0.f;            // -1..1, 左/右转请求
    sf::Vector2f aimDirection;          // 船头指向目标 (世界坐标, 非归一化表示"指向这里")

    // ── 主炮：扁平瞄准意图（替代旧 aimPoint/fireGun 两堆字段）──
    // fireControl: 火控开关。关 → 执行层不 track，炮保持相对静止(待机/丢目标兜底)。
    // mode: 0 = 指一个点(鼠标/直射, 无提前量); 1 = 追踪目标(执行层逐炮现算提前量)。
    // aimPos:   mode0 = 世界瞄准点(鼠标); mode1 = 目标位置。
    // targetVel: mode1 用(目标速度); mode0 未用。
    // fire: 扣扳机(只追踪不射 = fireControl 开 且 fire=false)。
    struct GunCmd {
        bool fireControl = false;
        int  mode        = 0;
        sf::Vector2f aimPos;
        sf::Vector2f targetVel;
        bool fire        = false;
    } gun;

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
