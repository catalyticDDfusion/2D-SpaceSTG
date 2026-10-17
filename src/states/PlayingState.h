#pragma once
#include "IGameState.h"
#include "../entity/ShipPlayer.h"
#include "../entity/ShipEnemy.h"
#include "../entities/Bullet.h"
#include "../entities/Missile.h"
#include "../ui/Ui.h"
#include "../ui/LevelEndPanel.h"
#include "../world/Bloom.h"
#include "../world/BattleWorld.h"
#include "../world/Camera.h"
#include "../world/PlayingRenderer.h"
#include "../world/PhysicsStep.h"
#include "../world/aimBox.h"

#include "../world/SimpleExhaustRenderer.h"
#include "../world/ExhaustImpingement.h"
#include "../world/effects.h"
#include "../cmd/PlayerCmd.h"
#include "../cmd/EnemyCmd.h"
#include "../fleet/FleetForce.h"
#include "../shipyard/ShipConfigIO.h"
#include "../levels/LevelDef.h"
#include "../levels/LevelSession.h"
#include <SFML/System/Clock.hpp>
#include <functional>
#include <list>
#include <vector>
#include <memory>
#include <random>
#include <string>

// ============================================================
// PlayingState — 游戏本体状态
// ============================================================

class PlayingState : public IGameState {
public:
    PlayingState();

    void handleEvent(const sf::Event& event, sf::RenderWindow& window) override;
    void update(float deltaTime) override;
    void render(sf::RenderWindow& window) override;
    // 本 tick 末尾的运动学推进（位姿唯一写点，晚于 render）—— 见 IGameState 时序说明
    void updateKinematics(float deltaTime) override;
    void onEnter() override;
    void onExit() override;

    // 窗口由 Game 在 push 前注入（唯一需要外部接线的东西；状态间切换全走导航回调）
    void setWindow(sf::RenderWindow* w) { m_window = w; }

    // 关卡：由 Game 在 push 前设置，onEnter → initWorld 按此查表生成
    void setLevelId(int id) { m_levelId = id; }

    // ── 导航回调（由 Game 接线，见 Game::buildMainMenu）──
    // 本状态不认识 StateMachine / Game / PausedState，只说"我想暂停 / 我想回主菜单"。
    // 空则说明没接，对应按键不响应。
    void setOnPause(std::function<void()> cb)      { m_onPause = std::move(cb); }
    void setOnQuitToMenu(std::function<void()> cb) { m_onQuitToMenu = std::move(cb); }

private:
    sf::RenderWindow* m_window = nullptr;

    std::function<void()> m_onPause;
    std::function<void()> m_onQuitToMenu;

    int m_levelId = 0;              // 关卡 id（Levels::findLevel 的查找键）

    // 用时累计 / 余韵倒计时 / 定格 / 结算数据 / 关卡推进器都在这里 ——
    // 本状态只问它"这一局该停了没"，不自己记时间。时间轴见 levels/LevelSession.h。
    Levels::LevelSession m_level;

    // 世界视图 + UI 视图 + zoom + look-ahead 阻尼偏移的唯一持有者。见 world/Camera.h。
    Camera m_camera;

    // ── 系统 ──
    // ★ m_physics 声明在 m_world 【之前】是有意的：它持有尾焰遮挡表，而玩家推进系统
    //   存的是该表的地址（见 spawnPlayer）。成员按【声明逆序】析构，排在这个位置
    //   才会 m_world 先析构（玩家先走），指针随玩家一起消失。
    PhysicsStep m_physics;

    // ── 游戏世界 ──
    // 实体容器 + 舰船配置文档；含"文档必须比实体活得久"的声明顺序约束，
    // 见 world/BattleWorld.h。物理 / 渲染 / 回收三个模块都只看它。
    BattleWorld m_world;
    GameUI m_ui;

    // ── Cmd 层 ──
    PlayerCmd m_playerCmd;
    EnemyCmd  m_enemyCmd;

    // ── 舰队层（敌方）──
    // 平铺舰队集合 + 抽象决策者。成员由关卡编组装配（spawnEnemies）；
    // 决策者当前为空 → update() 只走 seam，不改变任何行为。
    FleetForce m_enemyFleets;

    // ── 世界表现系统 ──
    BloomRenderer         m_bloom;
    ParticleSystem        m_particles;
    SimpleExhaustRenderer m_simpleExhaust;
    ExhaustImpingement    m_impingement;

    PlayingRenderer m_renderer;
    // 本帧遥测快照：update 里产出、render 里消费（小地图圆缘角度盘读 angle /
    //   angularVelocity / brakeDist_deg）。update 里那份是局部量，故在此缓存一份
    //   —— 与 GameUI 内部缓存同理，不参与任何跨帧逻辑。
    TelemetrySnapshot m_snap;

    // ── 关卡文字 ──
    // ★ 这两个不归渲染器所有：m_endPanel 还要接事件（handleEvent 转发）与推进飞入
    //   动画（update），m_levelStepText 的文字由当前步骤指针决定。
    TextRender            m_levelStepText;
    LevelEndPanel         m_endPanel;

    // ── FPS 统计（20 帧环形缓冲区）──
    sf::Clock m_fpsClock;         // 真实帧时间（含渲染耗时）
    float m_dtRing[20] = {};
    float m_dtSum = 0.f;
    int   m_ringIdx = 0;
    int   m_ringCount = 0;
    float m_fps = 0.f;

    sf::Vector2f m_mouseWorld;    // 本帧鼠标世界坐标（每帧算一次，不反复问 OS）

    // 左键被 UI 占用（消费按下→置真，抬起→清假；跨帧保持到松手）
    bool m_uiMouseCaptured = false;

    // ── 玩家无敌（调试用，F1 即时切换；纯运行时，不存盘、不进舰船定义）──
    //   生效点全在物理阶段：见 PhysicsStep::step 的 playerInvincible 参数说明。
    bool m_playerInvincible = false;

    // ── 敌舰导航调试（F2 切换；每 0.5s 打印角速度/节流/coast；纯运行时）──
    bool  m_debugNav = false;
    float m_debugNavTimer = 0.f;

    // ── 单步调试（F 冻结 + 逐 tick 步进，Enter 解冻；纯运行时，不存盘）──
    //   ★ m_stepApply 由 update 每帧算一次、同一 tick 的 updateKinematics 读它 ——
    //     两处必须同帧一致，否则“冻结”时物理停了但位姿仍在漂。
    bool m_stepMode    = false;   // 已进入单步模式（世界停摆）
    bool m_stepPending = false;   // 本帧收到一次步进请求
    bool m_stepApply   = false;   // 本帧放行（update 算 → updateKinematics 读）

    // ── 中键测试炮（甲弹对抗调试）──
    bool         m_testShot    = false;   // 本帧请求发射一枚测试弹
    sf::Vector2f m_testShotPos;           // 发射点（鼠标世界坐标，按下当帧换算）

    // ── 内部方法 ──
    void initWorld();
    void spawnPlayer(const Levels::LevelDef& level);   // 载文档 → 构造 → 出生朝向 → 挂依赖
    void spawnEnemies(const Levels::LevelDef& level);  // 按关卡表逐条生成（空表 = 空场）
    void destroyWorld();
    void rebuildUiView();  // 相机视图对齐窗口 + 重建模糊 RT

    void captureLevelResult(); // 终局采样：读双方实体 → 交回 m_level.finish()，一局一次
};
