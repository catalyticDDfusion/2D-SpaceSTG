#pragma once
#include <SFML/System/Vector2.hpp>
#include <vector>
#include "../fleet/FleetTypes.h"   // FleetRole（关卡编组用）

// ============================================================
// LevelDef — 关卡定义（硬编码数据表）
// ============================================================
// 一个关卡 = id(查找键) + 名字(显示) + 简报 + 玩家条目 + 敌人条目数组 + 条件双轨。
//
// ★ 设计约定：
//   - id 是【标识符】不是数组下标：查找走 findLevel 线性搜索，
//     故关卡在表中的顺序可任意调整、可留空号。
//   - shipFile 是【文件名 key】（data/ships/<shipFile>.txt），即
//     ShipConfigIO::findShipFile 的入参。不要写 txt 里的 name / prefabId 字段
//     —— 那两个当前并不唯一（多个 txt 共用同一 prefabId）。
//   - pos / vel / angleDeg 是出生瞬间写入 Body 的运动状态（构造参数 + setSpawnAngle）。
//     "无魔法直接改运动状态"约束针对运行期；出生初始化是唯一例外。
//
// ★ 条件双轨（steps / endConds）：
//   track 1 = steps    有序教学步骤。条件【锁存】—— 做过一次即永久成立，按序推进；
//                      列表走完 = 本关结束（故空教程关无需 endConds）。
//   track 2 = endConds 结束判定。条件【每帧重算】，任一成立即结束关卡；留空 = 无。
//   锁存与否由所在轨决定 → Condition 内不需要标志位。
//   ★ 条件一律【正向】（成立 = 触发）。"禁止类"改写成正向措辞，
//     例如"不能离开空域" → CondType::OutOfArea 放进 endConds。
// ============================================================

namespace Levels {

// ── 单条生成项（玩家与敌人共用同一结构）──
struct LevelSpawn {
    const char*  shipFile;   // data/ships/<shipFile>.txt
    sf::Vector2f pos;        // 世界坐标（Body 构造位置）
    sf::Vector2f vel;        // 初速 (m/s) —— Body 构造函数参数
    float        angleDeg;   // 初始朝向(度): 0 = 船头朝 +x(屏幕右), 正值 = 屏幕顺时针(y 向下)
    int          fleetId = -1;   // ★ 追加字段：所属舰队 id；-1 = 不入编（散兵）
};

// ── 条件类型 ──
enum class CondType {
    FireGun,          // 开过火
    LockTarget,       // 锁定过目标
    LaunchMissile,    // 发射过导弹
    ReactorStart,     // 反应堆启动
    MoveTo,           // 进入 point 为中心、size 为长宽的矩形内
    Annihilate,       // 敌方全灭
    OutOfArea,        // 离开 point 为中心、size 为长宽的矩形
};

// 结束判定的结果。仅 endConds 读，steps 忽略。
enum class EndResult : int { Win = 0, Lose = 1 };

// ── 一个条件 = 类型 + 显示文字 + 参数 ──
// 参数为【扁平字段】：各类型只读自己认识的那几个，其余保持默认值。
struct Condition {
    CondType     type   = CondType::FireGun;
    const char*  text   = "";             // 显示文字（硬编码阶段指向字面量，静态存储期）
    sf::Vector2f point;                   // 区域中心（世界坐标）；仅 MoveTo / OutOfArea 读
    sf::Vector2f size;                    // 区域长宽（全宽/全高，非半宽）；仅 MoveTo / OutOfArea 读
    EndResult    result = EndResult::Win; // 仅 endConds 读；steps 忽略
};

// ── 关卡初始化选项（开局状态覆写）──
//   与 LevelSpawn 的 pos/vel 同性质：只在出生那一刻生效。
//   这里的每一项都必须在【玩家实体构造完成之后】应用（构造链会把状态置回默认）。
struct LevelInit {
    // 反应堆热启：开局即 FLANK(COMBAT) 档 + 预加压到该档满油门稳态
    //   （T = T_OPT = 20 keV、P = √1×200 MPa = 200 MPa），跳过 STARTUP 冷堆爬升。
    bool reactorHotStart = false;
};

// ── 关卡舰队条目（编组定义）──
// 成员来源：enemies[i].fleetId == 本 id 的生成项。职能由关卡指定初值。
struct LevelFleet {
    int       id;              // 舰队 id（enemies[i].fleetId 引用它）
    FleetRole role = FleetRole::Core;
};

// ── 关卡 ──
// ★ 本表按【位置聚合初始化】书写：新增字段一律追加在末尾，
//   既有关卡条目省略即取默认值（在中间插入会静默错位）。
struct LevelDef {
    int          id;           // 查找键（标识符，非下标）
    const char*  name;         // 显示名：选关页按钮文字 + 简报页标题（两处共用同一字段）
    const char*  briefing;     // 简报正文：'' 内的 \n 即换行（sf::Text 原生支持）
    LevelSpawn   player;       // 玩家（单条）
    std::vector<LevelSpawn> enemies;
    std::vector<Condition>  steps;     // track 1：有序教学步骤，可空
    std::vector<Condition>  endConds;  // track 2：结束判定，空 = 无独立结束判定
    LevelInit    init;                 // ★ 初始化选项（末尾追加，可省略）
    // ★ 舰队编组（末尾追加）。每支舰队的 id + 职能；成员由 enemies[i].fleetId 指定。
    std::vector<LevelFleet> fleets;
};

// 全部关卡表。函数内静态：首次调用时构造，规避静态初始化顺序问题；
// 返回引用指向进程级存活对象，其元素指针可安全持有。
const std::vector<LevelDef>& allLevels();

const LevelDef* findLevel(int id);

}  // namespace Levels
