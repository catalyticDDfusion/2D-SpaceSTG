#pragma once
#include <SFML/System/Vector2.hpp>
#include <vector>

// ============================================================
// ShipCommand — 纯数据结构
// ============================================================
// 由 PlayerCmd 或 EnemyCmd 构建，由 ShipPlayer/ShipEnemy 执行。
// 完全不依赖 SFML 事件或游戏对象，任何输入源都能产出。
// ============================================================

class Body;  // 前向声明，避免依赖具体实体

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

    // ── 主炮 ──
    struct FireGun {
        bool active = false;
        sf::Vector2f aimPoint;          // 世界坐标瞄准点
    } fireGun;

    // ── 对舰导弹（玩家 C 键触发）──
    struct LaunchASM {
        bool active = false;
        Body* target = nullptr;     // FireControl 锁定目标
        int   count  = 4;           // 一次打几发
    } launchASM;

    // ── 动能拦截器（FireControl 自动触发，玩家/敌人通用）──
    struct LaunchInterceptor {
        std::vector<Body*> targets; // 本帧拦截的敌方导弹列表
    } launchInterceptor;

    // ── 核拦截弹（玩家 V 键触发，朝方向飞行）──
    struct LaunchNuke {
        bool active = false;
        sf::Vector2f aimPoint;      // 飞向的世界坐标点
    } launchNuke;

    // ── 旧版导弹（敌人 AI 用，保留兼容）──
    struct LaunchMissile {
        bool active = false;
        Body* target = nullptr;
        int guidanceMode = 2;           // 0=PP, 1=PN, 2=ImprovedPN
        float navGain = 5.f;
        int fuzeMode = 0;              // 0=Proximity, 1=Contact
        float proxDist = 200.f;
        float contactStandoff = 10.f;
        int salvoSize = 1;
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
