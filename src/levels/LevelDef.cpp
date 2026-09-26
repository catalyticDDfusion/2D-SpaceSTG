#include "LevelDef.h"

namespace Levels {

namespace {
// 玩家船：当前只有 data/ships/playerRemake.txt 一条
constexpr const char *kPlayerShip = "playerRemake";
} // namespace

// ============================================================
// 关卡表 —— 硬编码，直接在此增删关卡
// ============================================================
// 玩家条目：shipFile = 文件名 key，pos 世界坐标，vel 初速(m/s)，angleDeg 朝向(0 = 船头朝 +x)。
// 敌人条目：同上，数组为空即空场（PlayingState 已能处理空列表）。
// 步骤 / 结束判定：语义见 LevelDef.h 顶部「条件双轨」——
//   steps 有序、条件锁存（做过即过）；endConds 每帧重算、任一成立即结束；两轨都可留空。
// ★ 新增关卡后选关页会自动多出一个按钮（按钮由本表生成，无需改 UI 代码）；
//   顺序即选关页的排列顺序，与 id 无关。

const std::vector<LevelDef> &allLevels() {
    static const std::vector<LevelDef> kLevels = {

        // ── Level 1: 空场（无敌人）—— 管线与操控验证用 ──
        {
            1,
            "Level 01",                   // 占位名，可改
            "基础移动\n熟悉推进、转向。", // 简报正文（占位，\n 换行）
            {kPlayerShip, sf::Vector2f(800.f, 400.f), sf::Vector2f(0.f, 0.f), 0.f},
            {}, // 不生成敌人
            // track 1：教学步骤（占位内容，按需增删）
            {
                {CondType::ReactorStart, "先启动反应堆", {}, {}},
                // 目标空域：中心 + 长宽（全宽/全高）。600×600 与原 radius=300 的覆盖面相当。
                {CondType::MoveTo,
                 "qe转向, w启动加力,\nshift ctrl调整加力\nz x调整反应堆功率\n飞到标记点",
                 sf::Vector2f(9000.f, 400.f), sf::Vector2f(600.f, 600.f)},
                {CondType::MoveTo, "飞到下一个标记点", sf::Vector2f(8000.f, 1000.f),
                 sf::Vector2f(600.f, 600.f)},
            },
            {}, // track 2：留空 —— 本关无独立结束判定，步骤走完即结束
        },

        // ── Level 2: 关卡数据接管前那段硬编码编队的等价数据 ──
        // 旧代码 = 玩家出生点(800,400) + 偏移，此处已折算成绝对世界坐标。
        {
            2,
            "Level 02", // 占位名，可改
            "武器操作", // 简报正文（占位，\n 换行）
            {kPlayerShip, sf::Vector2f(800.f, 400.f), sf::Vector2f(0.f, 0.f), 0.f},
            {
                {"enemy_target", sf::Vector2f(2000.f, 400.f), sf::Vector2f(0.f, 0.f),
                 0.f}, // 玩家(800,400) + 旧偏移 (4000,   0)
            },
            {
                // track 1：教学步骤（占位内容，按需增删）
                {CondType::FireGun, "左键开火", {}, {}},
                {CondType::LockTarget, "右键锁定目标", {}, {}},
                {CondType::LaunchMissile, "c发射导弹\nv发射鼠标制导;空格引爆", {}, {}},
                {CondType::Annihilate, "消灭所有敌舰", {}, {}, EndResult::Win},
            },
            // track 2：敌方全灭 → 胜利
            {
                {CondType::Annihilate, "消灭所有敌舰", {}, {}, EndResult::Win},
            },
        },
        // 正常关卡
        {
            3,
            "Level 03", // 占位名，可改
            "交战",     // 简报正文（占位，\n 换行）
            {kPlayerShip, sf::Vector2f(800.f, 400.f), sf::Vector2f(0.f, 0.f), 0.f},
            {
                {"enemy_remake", sf::Vector2f(20000.f, 800.f), sf::Vector2f(0.f, 0.f), 0.f, 1},
                {"enemy_remake", sf::Vector2f(20000.f, 400.f), sf::Vector2f(0.f, 0.f), 0.f, 1},

            },
            {
                {CondType::Annihilate, "消灭所有敌舰", {}, {}, EndResult::Win},
            },
            {
                {CondType::Annihilate, "消灭所有敌舰", {}, {}, EndResult::Win},
            },
            // 编组示例：一艘舰队(Flag)，两名成员
            {}, {{1, FleetRole::Flag}},
        },
        // 超级高难关卡
        {
            4,
            "Level 04",   // 占位名，可改
            "高难度交战", // 简报正文（占位，\n 换行）
            {kPlayerShip, sf::Vector2f(800.f, 400.f), sf::Vector2f(0.f, 0.f), 0.f},
            {
                {"enemy_remake", sf::Vector2f(20000.f, 800.f), sf::Vector2f(0.f, 0.f), 0.f, 1},
                {"enemy_remake", sf::Vector2f(20000.f, 400.f), sf::Vector2f(0.f, 0.f), 0.f, 1},
                {"enemy_remake", sf::Vector2f(20000.f, 200.f), sf::Vector2f(0.f, 0.f), 0.f, 2},
                {"enemy_gunship", sf::Vector2f(20000.f, 300.f), sf::Vector2f(0.f, 0.f), 0.f, 2},
            },
            {
                {CondType::Annihilate, "消灭所有敌舰", {}, {}, EndResult::Win},
            },
            {
                {CondType::Annihilate, "消灭所有敌舰", {}, {}, EndResult::Win},
            },
            // ★ 初始化选项：反应堆热启 —— 开局即 FLANK(COMBAT) 档 + 预加压到 20 keV/200 MPa
            {true},
            // 编组示例：两支舰队（Flag / Screen）
            {{1, FleetRole::Flag}, {2, FleetRole::Screen}},
        },

        // ── Level 5: 正规敌方编队（旗舰为核心，主力/支援/屏护分工）──
        // 职能→模式：Flag/Core=同航(Parallel)、Support=飞掠(Flythrough)、Screen=环绕(Orbit)。
        // 开发者在下面编组：role 定分工，fleetId 定归属。
        {
            5,
            "Level 05",
            "敌方正规编队\n旗舰为核心编队：主力同航铰住、\n支援舰飞掠突袭、屏护舰游走。\n消灭所有敌舰。",
            {kPlayerShip, sf::Vector2f(800.f, 400.f), sf::Vector2f(0.f, 0.f), 0.f},
            {
                // 旗舰队（Flag → 同航战）：重炮主力
                {"enemy_gunship", sf::Vector2f(20000.f, 400.f), sf::Vector2f(0.f, 0.f), 0.f, 1},
                // 核心队（Core → 同航战）：跟随主力形成战线
                {"enemy_remake", sf::Vector2f(20000.f, 150.f), sf::Vector2f(0.f, 0.f), 0.f, 2},
                {"enemy_remake", sf::Vector2f(20000.f, 650.f), sf::Vector2f(0.f, 0.f), 0.f, 2},
                // 支援队（Support → 飞掠）：打了就跑的突击队
                {"enemy_remake", sf::Vector2f(21500.f, 900.f), sf::Vector2f(0.f, 0.f), 0.f, 3},
                {"enemy_remake", sf::Vector2f(21500.f, -100.f), sf::Vector2f(0.f, 0.f), 0.f, 3},
                // 屏护队（Screen → 环绕）：游走掩护
                {"enemy_remake", sf::Vector2f(21000.f, 400.f), sf::Vector2f(0.f, 0.f), 0.f, 4},
            },
            {
                {CondType::FireGun, "左键开火", {}, {}},
                {CondType::Annihilate, "消灭所有敌舰", {}, {}, EndResult::Win},
            },
            {
                {CondType::Annihilate, "消灭所有敌舰", {}, {}, EndResult::Win},
            },
            {},  // 初始化选项：默认
            {
                {1, FleetRole::Flag},
                {2, FleetRole::Core},
                {3, FleetRole::Support},
                {4, FleetRole::Screen},
            },
        },

    };
    return kLevels;
}

const LevelDef *findLevel(int id) {
    for (const LevelDef &lv : allLevels()) {
        if (lv.id == id)
            return &lv;
    }
    return nullptr;
}

} // namespace Levels
