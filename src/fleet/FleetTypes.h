#pragma once
#include <SFML/System/Vector2.hpp>
#include <cstdint>

// ============================================================
// FleetTypes — 舰队层纯数据定义（无依赖）
// ============================================================
// 设计基调：
//   - 舰队【平铺】：没有分舰队层级。一个阵营 = 若干支舰队。
//   - 职能固定 4 种：Flag / Core / Screen / Support。
//   - 指挥【统一下令】：一个（抽象的）决策者一次给每支舰队发一条 FleetOrder。
//   - 编组在关卡由开发者写死，开局后成员不再变动；【职能】运行期可变（规则留接口）。
//   - ownerType 由上层决定，本层不出现"敌方"字样（为己方舰队预留）。
// ============================================================

// ── 舰队职能 ──
// Flag    : 旗舰（决策者概念上所在 / 编队锚定舰）
// Core    : 核心（跟随旗舰）
// Screen  : 屏护（拦截、掩护）
// Support : 支援（火力/辅助）
enum class FleetRole : std::uint8_t {
    Flag = 0,
    Core,
    Screen,
    Support,
};

// ── 舰队意图（决策者输出）──
enum class FleetIntent : std::uint8_t {
    Orbit,          // 定距环绕（战斗线）
    Flythrough,     // 飞掠 / 导弹突击（锁定航向一次攻击波，带弹船顺带丢弹）
};

// ── 舰队命令（决策者 → 舰队，单向纯数据）──
struct FleetOrder {
    FleetIntent  intent = FleetIntent::Orbit;
    sf::Vector2f anchor{0.f, 0.f};              // 舰队期望锚点（世界系）
    sf::Vector2f anchorVel{0.f, 0.f};           // 锚点期望速度（前导量）
    sf::Vector2f anchorAccel{0.f, 0.f};         // 锚点期望加速度（前导量；环绕=向心）
    sf::Vector2f facing{1.f, 0.f};              // 舰队朝向轴（编队偏移沿它排布）
    bool         forwardCone = false;           // 前向锥约束：禁反向/横船
    sf::Vector2f coneDir{1.f, 0.f};             // 前向锥中心方向（通常=指向目标）
    bool         weaponsFree = false;           // 开火许可（按意图阶段下发）
};

// ── 舰队聚合快照（决策输入）──
struct FleetState {
    FleetRole    role       = FleetRole::Core;
    sf::Vector2f centroid{0.f, 0.f};            // 舰队质心（世界系）
    sf::Vector2f meanVelocity{0.f, 0.f};        // 平均速度
};

// ── 成员信息（上层每帧喂入，舰队层不持实体/指针）──
// 下标 = BattleWorld::enemies 的稳定下标，与 Fleet 的成员下标一致。
struct FleetMemberInfo {
    sf::Vector2f pos{0.f, 0.f};
    sf::Vector2f vel{0.f, 0.f};
    bool  alive       = false;   // 存活（非残骸/未死）
    bool  canManeuver = false;   // 尚有推进能力（引擎完好且有余料）→ 否则 detach
};

// ── 决策者输入的世界信息（只读）──
struct FleetWorld {
    sf::Vector2f playerPos{0.f, 0.f};
    sf::Vector2f playerVel{0.f, 0.f};
};
