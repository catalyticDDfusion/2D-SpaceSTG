#pragma once
#include "IGameState.h"
#include "../entity/ShipPlayer.h"
#include "../entity/ShipEnemy.h"
#include "../entities/Bullet.h"
#include "../entities/Missile.h"
#include "../ui/Ui.h"
#include "../world/Bloom.h"
#include "../world/aimBox.h"

#include "../world/SimpleExhaustRenderer.h"
#include "../world/ExhaustImpingement.h"
#include "../world/effects.h"
#include "../cmd/PlayerCmd.h"
#include "../cmd/EnemyCmd.h"
#include "../shipyard/ShipConfigIO.h"
#include <SFML/System/Clock.hpp>
#include <list>
#include <vector>
#include <memory>
#include <random>

// ============================================================
// PlayingState — 游戏本体状态
// ============================================================

class PlayingState : public IGameState {
public:
    PlayingState();
    // 外部舰船配置（编辑器测试用）：跳过 data/ships 文件加载，直接用传入文档
    PlayingState(ShipConfigIO::ShipDocument player, ShipConfigIO::ShipDocument enemy);

    void handleEvent(const sf::Event& event, sf::RenderWindow& window) override;
    void update(float deltaTime) override;
    void render(sf::RenderWindow& window) override;
    void onEnter() override;
    void onExit() override;

    const sf::View& getGameView() const { return m_gameView; }
    sf::View&       getGameViewRef()    { return m_gameView; }
    sf::RenderWindow* getWindow()       { return m_window; }
    void setWindow(sf::RenderWindow* w) { m_window = w; }

    // 供 PlayingState::handleEvent 中 lambda 访问
    ShipPlayer* getPlayer() const { return m_playerShip.get(); }

private:
    sf::RenderWindow* m_window = nullptr;

    sf::View m_gameView;
    sf::View m_uiView;
    sf::FloatRect m_letterboxViewport{{0.f, 0.f}, {1.f, 1.f}};
    float m_currentZoom = 1.0f;

    // ── 游戏世界 ──
    std::unique_ptr<ShipPlayer> m_playerShip;
    std::list<ShipEnemy> m_enemies;
    std::vector<Bullet> m_bullets;
    std::vector<Bullet> m_fragments;       // 破片 (复用 Bullet, 短寿命)
    std::list<Missile> m_missiles;
    std::vector<warHeadExplosion> m_explosions;
    GameUI m_ui;
    int m_bulletId = 0;
    std::mt19937 m_rng{42};               // 破片生成 RNG (固定种子可复现)

    // ── 外部舰船配置（编辑器测试）──
    bool m_useExternalCfg = false;
    ShipConfigIO::ShipDocument m_externalPlayer;
    ShipConfigIO::ShipDocument m_externalEnemy;

    // ── Cmd 层 ──
    PlayerCmd m_playerCmd;
    EnemyCmd  m_enemyCmd;

    // ── 系统 ──
    BloomRenderer         m_bloom;
    ParticleSystem        m_particles;

    SimpleExhaustRenderer  m_simpleExhaust;
    ExhaustImpingement     m_impingement;

    // ── 瞄准框 ──
    EnemyAimBox    m_enemyAimBox;
    MissileAimBox  m_missileAimBox;
    myMissileAimBox m_myMissileAimBox;
    myPos          m_myPosAimBox;
    MouseCrosshair m_mouseCrosshair;

    // ── FPS 统计（20 帧环形缓冲区）──
    sf::Clock m_fpsClock;         // 真实帧时间（含渲染耗时）
    float m_dtRing[20] = {};
    float m_dtSum = 0.f;
    int   m_ringIdx = 0;
    int   m_ringCount = 0;
    float m_fps = 0.f;

    // ── 预计算鼠标坐标（每帧一次，避免 OS 重复查询）──
    sf::Vector2f m_mouseWorld;  // 游戏世界坐标
    sf::Vector2f m_mouseUI;     // UI 坐标

    // ── 内部方法 ──
    void initWorld();
    void destroyWorld();
    void applyLetterbox();  // 根据当前窗口大小计算并应用 letterbox viewport
    void updateEntities(float deltaTime);
    void processCollisions(float dt);
    void detonateBeamNukes();  // 空格：引爆己方驾束核弹（当前位置空爆）
    void cleanupDeadEntities();
    static float getDist(sf::Vector2f a, sf::Vector2f b);
};
