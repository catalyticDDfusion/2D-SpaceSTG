#pragma once
#include <SFML/System/Vector2.hpp>
#include "../contract/EngageMode.h"   // EngageMode / WeaponGroup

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
        // 备弹点名（AmmoSelectWidget → UICommand → 这里）：切到指定槽；<0 = 不切。
        // ★ 只带槽号：与 HUD 显示同源（面板以首门主炮槽表为准），执行层按槽号直选。
        int  selectSlot  = -1;
    } gun;

    // ── 导弹选型（AmmoSelectWidget → UICommand → 这里）──
    // 点名要选的弹种 id（nullptr = 不切）。指向注册表驻留字符串，进程级存活。
    // 导引率/引信/近炸距离不在 cmd 层：它们是弹的自我描述（MissileAmmoType）。
    struct MissileCmd {
        const char* selectAmmoId        = nullptr;   // 反舰弹点名
        const char* selectInterceptorId = nullptr;   // 拦截弹点名
    } missile;

    // ── 武器组交战模式（AmmoSelectWidget 三态按钮 → UICommand → 这里）──
    // group < 0 = 本次无模式变更（此时 mode 无意义）。
    struct WeaponModeCmd {
        int        group = -1;                  // WeaponGroup
        EngageMode mode  = EngageMode::Auto;
    } weaponMode;

    // ── 对舰导弹（玩家 C 键 / 敌人 AI 按节奏投送）──
    struct LaunchASM {
        bool active = false;
        int  count  = 0;    // 单轮投送量(发)；0 = 用 ShipConfig.combat.asmSalvoCount
    } launchASM;

    // ── 鼠标制导核弹（玩家 V 键触发）──
    // ★ 不是拦截弹：本弹没有实体目标，靠驾束制导 —— 玩家鼠标实时指定世界指向点，
    //   由 PlayingState 每帧同步进 FireControl，再经 LaunchCommand::aimSource 交给导弹逐帧回读。
    struct LaunchNuke {
        bool active = false;
    } launchNuke;

    // ── 引爆己方驾束核弹（玩家空格触发）──
    struct DetonateNuke {
        bool active = false;
    } detonateNuke;

    // ── 反应堆 ──
    struct ReactorCmd {
        bool active = false;
        enum Mode { NONE = -1, STARTUP = 0, STANDBY, COMBAT, SHUTDOWN, DEPRESS };
        Mode mode = NONE;
        // 平衡温度设定（反应堆栏位的可拖动条）：mode == NONE 时表示"只改平衡温度，不切模式"
        bool  setEquilTemp  = false;
        float equilTemp_keV = 20.f;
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
