#pragma once
#include <SFML/System/Vector2.hpp>
#include <vector>

// ============================================================
// LevelDef — 关卡定义（硬编码数据表）
// ============================================================
// 一个关卡 = id(查找键) + 名字(显示) + 胜利条件模式(占位) + 玩家条目 + 敌人条目数组。
// PlayingState::initWorld 按 id 查表生成；选关页 / 简报页读同一张表。
//
// ★ 设计约定：
//   - id 是【标识符】不是数组下标：查找走 findLevel 线性搜索，
//     故关卡在表中的顺序可任意调整、可留空号。
//   - shipFile 是【文件名 key】（data/ships/<shipFile>.txt），即
//     ShipConfigIO::findShipFile 的入参。不要写 txt 里的 name / prefabId 字段
//     —— 那两个当前并不唯一（多个 txt 共用同一 prefabId）。
//   - pos / vel / angleDeg 是出生瞬间写入 Body 的运动状态（构造参数 + setSpawnAngle）。
//     "无魔法直接改运动状态"约束针对运行期；出生初始化是唯一例外。
// ============================================================

namespace Levels {

// ── 单条生成项（玩家与敌人共用同一结构）──
struct LevelSpawn {
    const char*  shipFile;   // data/ships/<shipFile>.txt
    sf::Vector2f pos;        // 世界坐标（Body 构造位置）
    sf::Vector2f vel;        // 初速 (m/s) —— Body 构造函数参数
    float        angleDeg;   // 初始朝向(度): 0 = 船头朝 +x(屏幕右), 正值 = 屏幕顺时针(y 向下)
};

// ── 关卡 ──
struct LevelDef {
    int          id;           // 查找键（标识符，非下标）
    const char*  name;         // 显示名（只表功能，不参与查找）
    int          victoryMode;  // 胜利条件模式：取值待定，当前 PlayingState 不消费
    LevelSpawn   player;       // 玩家（单条）
    std::vector<LevelSpawn> enemies;
};

// 全部关卡表。函数内静态：首次调用时构造，规避静态初始化顺序问题；
// 返回引用指向进程级存活对象，其元素指针可安全持有。
const std::vector<LevelDef>& allLevels();

// 按 id 线性查找；找不到返回 nullptr。
const LevelDef* findLevel(int id);

}  // namespace Levels
