#include "LevelDef.h"

namespace Levels {

namespace {
// 玩家船：当前只有 data/ships/playerRemake.txt 一条
constexpr const char* kPlayerShip = "playerRemake";
}  // namespace

// ============================================================
// 关卡表 —— 硬编码，直接在此增删关卡
// ============================================================
// 玩家条目：shipFile = 文件名 key，pos 世界坐标，vel 初速(m/s)，angleDeg 朝向(0 = 船头朝 +x)。
// 敌人条目：同上，数组为空即空场（PlayingState 已能处理空列表）。
// ★ 新增关卡后选关页会自动多出一个按钮（按钮由本表生成，无需改 UI 代码）；
//   顺序即选关页的排列顺序，与 id 无关。

const std::vector<LevelDef>& allLevels() {
    static const std::vector<LevelDef> kLevels = {

        // ── Level 1: 空场（无敌人）—— 管线与操控验证用 ──
        {
            1,
            "Level 01",   // 占位名，可改
            0,            // victoryMode: 取值待定
            { kPlayerShip, sf::Vector2f(800.f, 400.f), sf::Vector2f(0.f, 0.f), 0.f },
            {},           // 不生成敌人
        },

        // ── Level 2: 关卡数据接管前那段硬编码编队的等价数据 ──
        // 旧代码 = 玩家出生点(800,400) + 偏移，此处已折算成绝对世界坐标。
        {
            2,
            "Level 02",   // 占位名，可改
            0,            // victoryMode: 取值待定
            { kPlayerShip, sf::Vector2f(800.f, 400.f), sf::Vector2f(0.f, 0.f), 0.f },
            {
                { "enemy_gunship", sf::Vector2f(8800.f, 400.f), sf::Vector2f(0.f, 0.f), 0.f },  // 旧偏移 (8000,   0)
                { "enemy_remake",  sf::Vector2f(8800.f, 800.f), sf::Vector2f(0.f, 0.f), 0.f },  // 旧偏移 (8000, 400)
            },
        },

    };
    return kLevels;
}

const LevelDef* findLevel(int id) {
    for (const LevelDef& lv : allLevels()) {
        if (lv.id == id) return &lv;
    }
    return nullptr;
}

}  // namespace Levels
