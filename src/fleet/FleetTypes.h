#pragma once
#include <SFML/System/Vector2.hpp>
#include <cstdint>

// ============================================================
// FleetTypes — 舰队层纯数据定义（无依赖）
// ============================================================
// 设计基调（已定）：
//   - 舰队【平铺】：没有分舰队层级。一个阵营 = 若干支舰队。
//   - 职能固定 4 种：Flag / Core / Screen / Support。
//   - 指挥【统一下令】：一个（抽象的）决策者一次给每支舰队发一条 FleetOrder。
//   - 编组在关卡由开发者写死，开局后成员不再变动；【职能】运行期可变（规则留接口）。
//   - 必须为"己方舰队"预留位置：本层不出现"敌方"字样，ownerType 由上层决定。
//
// ★ 本文件只承载【数据结构】。所有决策律（意图怎么选、锚点怎么算、orbit/flythrough
//   的判定与轨迹）留待下一轮，由主人提供算法后填充 —— 此处不写任何公式/常数。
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
// ★ 占位最小集：具体取值与语义由下一轮决策律确定，可增删。
enum class FleetIntent : std::uint8_t {
    Hold = 0,       // 保持
    Approach,       // 接近
    Orbit,          // 环绕
    Flythrough,     // 飞掠
    Screen,         // 屏护
    Withdraw,       // 脱离
};

// ── 舰队命令（决策者 → 舰队，单向纯数据）──
// 与 ShipCommand 同风格：由决策者写，由舰队/单舰读。
// ★ 字段为骨架占位。决策律确定后按需增删；当前一律只给中性默认值。
struct FleetOrder {
    FleetIntent  intent      = FleetIntent::Hold;
    int          targetId    = -1;              // 目标实体 id（-1 = 无）
    sf::Vector2f anchor{0.f, 0.f};              // 舰队期望锚点（世界系）
    sf::Vector2f anchorVel{0.f, 0.f};           // 锚点期望速度（前导量）
    float        standoff    = 0.f;             // 交战/环绕半径（m）
    float        orbitDir    = 1.f;             // 环绕方向 +1 / -1
    int          formation   = 0;               // 编队型（取值待定）
    bool         weaponsFree = false;           // 自由开火
};

// ── 舰队聚合快照（决策输入，占位）──
// 由舰队成员聚合而成；具体聚合口径（质心/均速/加速度等）留待决策律。
struct FleetState {
    int          id         = -1;
    FleetRole    role       = FleetRole::Core;
    sf::Vector2f centroid{0.f, 0.f};            // 舰队质心（世界系）
    sf::Vector2f meanVelocity{0.f, 0.f};        // 平均速度
    int          aliveCount = 0;                // 存活成员数
};
