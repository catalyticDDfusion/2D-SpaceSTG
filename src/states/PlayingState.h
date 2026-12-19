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
#include "../world/HitFlash.h"
#include "../cmd/PlayerCmd.h"
#include "../cmd/EnemyCmd.h"
#include "../fleet/FleetForce.h"
#include "../shipyard/ShipConfigIO.h"
#include "../levels/LevelDef.h"
#include "../levels/LevelSession.h"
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
    void updateKinematics(float deltaTime) override;
    void onEnter() override;
    void onExit() override;

    void setWindow(sf::RenderWindow* w) { m_window = w; }

    void setLevelId(int id) { m_levelId = id; }

    // 遥感瞄准的“等效鼠标像素”（相对主窗口，可越出窗口范围）；仅 remoteScopeActive() 时有指向意义。
    const sf::Vector2f& remoteScopeAimPixel() const { return m_remoteScopeVirtualPx; }
    bool remoteScopeActive() const { return m_remoteScopeActive; }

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


    PhysicsStep m_physics;


    BattleWorld m_world;
    GameUI m_ui;

    PlayerCmd m_playerCmd;
    EnemyCmd  m_enemyCmd;


    FleetForce m_enemyFleets;

    BloomRenderer         m_bloom;
    HitFlashSystem        m_hitFlashes;
    ParticleSystem        m_particles;
    SimpleExhaustRenderer m_simpleExhaust;
    ExhaustImpingement    m_impingement;

    PlayingRenderer m_renderer;

    TelemetrySnapshot m_snap;

    // ── 关卡文字 ──
    // ★ 这两个不归渲染器所有：m_endPanel 还要接事件（handleEvent 转发）与推进飞入
    //   动画（update），m_levelStepText 的文字由当前步骤指针决定。
    TextRender            m_levelStepText;
    LevelEndPanel         m_endPanel;

    float m_dtRing[20] = {};
    float m_dtSum = 0.f;
    int   m_ringIdx = 0;
    int   m_ringCount = 0;
    float m_fps = 0.f;

    sf::Vector2f m_mouseWorld;    // 本帧鼠标世界坐标（每帧算一次，不反复问 OS）
    bool m_remoteScopeActive = false;   // 按住 Tab：小地图卡片临时改为遥感镜头
    sf::Vector2f m_remoteScopeVirtualPx; // 遥感瞄准的等效鼠标像素（不随系统回中而改变）

    // 左键被 UI 占用（消费按下→置真，抬起→清假；跨帧保持到松手）
    bool m_uiMouseCaptured = false;

    bool m_playerInvincible = false;

    bool  m_showUi = true;             // F2：整块 UI 开关（关掉时只留帧率，对比 UI 开销用）
    bool  m_autoAim    = false;   // Alt：主炮吸附鼠标附近敌人（完整预瞄）
    bool  m_altHeld    = false;   // Alt 的按下沿锁存：忽略系统按键重复，松开才复位
    bool  m_debugNav   = false;
    float m_debugNavTimer = 0.f;


    bool m_stepMode    = false;   // 已进入单步模式（世界停摆）
    bool m_stepPending = false;   // 本帧收到一次步进请求
    bool m_stepApply   = false;   // 本帧放行（update 算 → updateKinematics 读）

    bool         m_spawnSwarm    = false;   // 本帧请求虚空生成一批测试导弹
    sf::Vector2f m_spawnSwarmPos;           // 生成点（鼠标世界坐标，按下当帧换算）
    float        m_statsTimer    = 0.f;     // 调试统计行的刷新计时
    float        m_msCmd = 0.f, m_msPhys = 0.f, m_msClean = 0.f, m_msRender = 0.f;  // 分段耗时 EMA (ms)
    float        m_msKin = 0.f;             // 帧末运动学（updateKinematics）耗时 EMA (ms)
    float        m_msRenderRaw = 0.f;       // render() 写、update() 折进 EMA（跨函数传值）
    float        m_uiMs[6] = {};            // 覆盖层分段耗时 EMA (ms)：UI/地图/读数/关卡字/损伤图/准星
    float        m_worldMs[6] = {};         // 世界层分段 EMA (ms)：本体/分组框/拖尾/尾焰/子弹泛光/命中闪光
    float        m_solidMs[7] = {};         // PHYS 内 solidImpact 分段 EMA (ms)：导弹/子弹/破片/破片碰撞/破片生成/Compute/ApplyImpact
    float        m_msKinRaw = 0.f;          // updateKinematics() 写、update() 折进 EMA
    int          m_peakBullets = 0;         // 刷新周期内的峰值子弹数（物理阶段后、回收前）
    int          m_peakFragments = 0;       // 刷新周期内的峰值破片数
    int          m_peakFragRounds = 0;      // 刷新周期内单帧最多破片级联轮数
    int          m_peakFragHits = 0;        // 刷新周期内单帧最多破片命中数
    int          m_peakFragSpawned = 0;     // 刷新周期内单帧最多生成子破片数

    void initWorld();
    bool spawnPlayer(const Levels::LevelDef& level);   // 载文档 → 构造 → 出生朝向 → 挂依赖
    void spawnEnemies(const Levels::LevelDef& level);  // 按关卡表逐条生成（空表 = 空场）
    void spawnTestMissileSwarm(sf::Vector2f center);   // 中键：虚空生成一批导弹（性能测试）
    void leaveRemoteScope();
    void cycleMainGunSlot(int direction);              // 滚轮切换主炮塔弹药槽（遥感模式）
    void destroyWorld();
    void rebuildUiView();  // 相机视图对齐窗口 + 重建模糊 RT

    void captureLevelResult(); // 终局采样：读双方实体 → 交回 m_level.finish()，一局一次
};
