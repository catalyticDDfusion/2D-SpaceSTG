#include "LevelDef.h"

namespace Levels {

namespace {
constexpr const char *kPlayerShip = "playerRemake";
} // namespace

// ============================================================
// 关卡表 —— 硬编码，直接在此增删关卡
// ============================================================

const std::vector<LevelDef> &allLevels() {
    static const std::vector<LevelDef> kLevels = {

        {
            1,
            "Level 01",
            "基础移动\n熟悉推进、转向。",
            {kPlayerShip, sf::Vector2f(800.f, 400.f), sf::Vector2f(0.f, 0.f), 0.f},
            {},
            {
                {CondType::ReactorStart, "先启动反应堆", {}, {}},
                {CondType::MoveTo,
                 "qe转向, w启动加力,\nshift ctrl调整加力\nz x调整反应堆功率\n飞到标记点",
                 sf::Vector2f(9000.f, 400.f), sf::Vector2f(600.f, 600.f)},
                {CondType::MoveTo, "飞到下一个标记点", sf::Vector2f(8000.f, 1000.f),
                 sf::Vector2f(600.f, 600.f)},
            },
            {}, // track 2：留空 —— 本关无独立结束判定，步骤走完即结束
            {},
            {},
        },

        {
            2,
            "Level 02",
            "武器操作",
            {kPlayerShip, sf::Vector2f(800.f, 400.f), sf::Vector2f(0.f, 0.f), 0.f},
            {
                {"enemy_target", sf::Vector2f(1000.f, 400.f), sf::Vector2f(0.f, 0.f),
                 0.f},
            },
            {
                {CondType::FireGun, "左键开火", {}, {}},
                {CondType::LockTarget, "右键锁定目标", {}, {}},
                {CondType::LaunchMissile, "c发射导弹\nv发射鼠标制导;空格引爆", {}, {}},
                {CondType::Annihilate, "消灭所有敌舰", {}, {}, EndResult::Win},
            },
            {
                {CondType::Annihilate, "消灭所有敌舰", {}, {}, EndResult::Win},
            },
            {},
            {},
        },
        {
            3,
            "Level 03",
            "交战",
            {kPlayerShip, sf::Vector2f(800.f, 400.f), sf::Vector2f(0.f, 0.f), 0.f},
            {
                {"enemy_remake", sf::Vector2f(2000.f, 600.f), sf::Vector2f(0.f, 0.f), 0.f, 1},
                {"enemy_remake", sf::Vector2f(2000.f, 400.f), sf::Vector2f(0.f, 0.f), 0.f, 1},

            },
            {
                {CondType::Annihilate, "消灭所有敌舰", {}, {}, EndResult::Win},
            },
            {
                {CondType::Annihilate, "消灭所有敌舰", {}, {}, EndResult::Win},
            },
            {},
            {{1, FleetRole::Flag}},
        },
        {
            4,
            "Level 04",
            "高难度交战",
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
            {{1, FleetRole::Flag}, {2, FleetRole::Screen}},
        },

        // ── Level 5: 正规敌方编队（旗舰 + 支援，两舰队）──
        // 职能→模式：Flag=同航(Parallel)、Support=飞掠(Flythrough)。
        {
            5,
            "Level 05",
            "我们发现了一支敌方编队\n消灭所有敌舰。",
            {kPlayerShip, sf::Vector2f(800.f, 400.f), sf::Vector2f(0.f, 0.f), 0.f},
            {
                {"enemy_gunship", sf::Vector2f(20000.f, 400.f), sf::Vector2f(0.f, 0.f), 0.f, 1},
                {"enemy_gunship", sf::Vector2f(20000.f, 200.f), sf::Vector2f(0.f, 0.f), 0.f, 1},
                {"enemy_remake", sf::Vector2f(21000.f, 700.f), sf::Vector2f(0.f, 0.f), 0.f, 2},
                {"enemy_remake", sf::Vector2f(21000.f, 100.f), sf::Vector2f(0.f, 0.f), 0.f, 2},
            },
            {
                {CondType::FireGun, "左键开火", {}, {}},
                {CondType::Annihilate, "消灭所有敌舰", {}, {}, EndResult::Win},
            },
            {
                {CondType::Annihilate, "消灭所有敌舰", {}, {}, EndResult::Win},
            },
            {},
            {
                {1, FleetRole::Flag},
                {2, FleetRole::Support},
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
