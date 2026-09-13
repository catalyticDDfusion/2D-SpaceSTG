#pragma once
#include "IGameState.h"
#include "../entity/ShipPlayer.h"
#include "../entity/ShipEnemy.h"
#include "../entities/Bullet.h"
#include "../entities/Missile.h"
#include "../ui/Ui.h"
#include "../ui/LevelEndPanel.h"
#include "../world/Bloom.h"
#include "../world/aimBox.h"

#include "../world/SimpleExhaustRenderer.h"
#include "../world/ExhaustImpingement.h"
#include "../world/effects.h"
#include "../cmd/PlayerCmd.h"
#include "../cmd/EnemyCmd.h"
#include "../shipyard/ShipConfigIO.h"
#include "../levels/LevelDirector.h"
#include "../levels/LevelResult.h"
#include <SFML/System/Clock.hpp>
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
    void onEnter() override;
    void onExit() override;

    const sf::View& getGameView() const { return m_gameView; }
    sf::View&       getGameViewRef()    { return m_gameView; }
    sf::RenderWindow* getWindow()       { return m_window; }
    void setWindow(sf::RenderWindow* w) { m_window = w; }

    // 关卡：由 Game 在 push 前设置，onEnter → initWorld 按此查表生成。
    void setLevelId(int id) { m_levelId = id; }

    // 供 PlayingState::handleEvent 中 lambda 访问
    ShipPlayer* getPlayer() const { return m_playerShip.get(); }

private:
    sf::RenderWindow* m_window = nullptr;

    int m_levelId = 0;              // 关卡 id（Levels::findLevel 的查找键）

    // 关卡推进器：并行双轨（教学步骤 + 结束判定），运行状态由它自己持有，
    // 不写回关卡表（表是进程级 static，重开关卡会残留）。
    Levels::LevelDirector m_levelDirector;

    // ── 关卡结算统计 ──
    // 采样点 = 关卡刚结束的那一帧（LevelDirector::update 返回 true），一局只采一次，
    // 之后冻结。数据的消费（结算界面）未做 —— 本状态只负责填好并留住它。
    float               m_elapsed_s = 0.f;   // 模拟时间累计（暂停期间本状态不更新 → 不计）
    Levels::LevelResult m_levelResult;

    // ── 结算定格 ──
    // 本局结束 → 世界再正常跑 m_endDelay_s（余韵）→ 归零即 m_worldFrozen
    // → update 整体短路（世界停摆，只走 render）→ 画结算面板。
    float m_endDelay_s   = 0.f;     // 距定格的剩余秒数，>0 表示还在余韵里
    bool  m_worldFrozen  = false;   // 已定格：世界不再推进
    bool  m_endTriggered = false;   // 本局结束已触发（防重复采数/重起倒计时）
    bool  m_playerLost   = false;   // 触发时玩家已阵亡 → 任务失败（阵亡即败，互毁也算败）

    sf::View m_gameView;
    sf::View m_uiView;
    float m_currentZoom = 1.0f;
    sf::Vector2f m_camOffset{0.f, 0.f};   // ★ 阻尼后的鼠标 look-ahead 偏移（相对玩家，不是绝对中心）
                                          //   只阻尼偏移量：若改成阻尼绝对中心，一阶滞后会产生 v·τ 的
                                          //   稳态偏移（方向 = 速度方向）→ 船朝世界速度方向漂。

    // ── 游戏世界 ──
    std::unique_ptr<ShipPlayer> m_playerShip;
    std::list<ShipEnemy> m_enemies;
    std::vector<Bullet> m_bullets;
    std::vector<Bullet> m_fragments;       // 破片 (复用 Bullet, 短寿命)
    std::list<Missile> m_missiles;
    GameUI m_ui;
    int m_bulletId = 0;
    std::mt19937 m_rng{42};               // 破片生成 RNG (固定种子可复现)

    // ── 舰船配置文档（运行时持有）──
    // doc 全程成员持有：cfg 的 const char* 指向 strings 池，
    // 舰船存续期间 doc 必须存活（Gun/Ciws/Magazine/ArmorSystem 拷贝了这些指针）。
    ShipConfigIO::ShipDocument m_playerCfgDoc;   // initWorld 落位的运行时文档
    // 敌舰文档：每条敌舰一份（不同 prefab 的 const char* 各指向自己的 strings 池）。
    // 元素必须先定容再 load —— 定容后不再扩容，strings(deque) 元素地址稳定，
    // 敌舰存续期间本 vector 必须保持存活（Gun/Ciws/Magazine 拷贝了这些指针）。
    std::vector<ShipConfigIO::ShipDocument> m_enemyCfgDocs;

    // ── Cmd 层 ──
    PlayerCmd m_playerCmd;
    EnemyCmd  m_enemyCmd;

    // ── 系统 ──
    BloomRenderer         m_bloom;
    ParticleSystem        m_particles;

    SimpleExhaustRenderer  m_simpleExhaust;
    ExhaustImpingement     m_impingement;

    // 尾焰遮挡(阴影): 每帧由 m_impingement 数据重建, 玩家尾焰(JetExhaust)读取
    std::vector<ExhaustOccluder> m_exhaustOccluders;

    // ── 瞄准框 ──
    enemyAimBox           m_enemyAimBox;
    enemyMissileAimBox    m_enemyMissileAimBox;
    playerMissileBox      m_playerMissileBox;
    playerBox             m_playerBox;
    debrisBox             m_debrisBox;   // 残骸(敌舰死后中立目标)
    levelTargetBox        m_levelTargetBox;  // 关卡目标空域(∟ 角标矩形 + ↓ 箭头)
    MouseCrosshair        m_mouseCrosshair;

    // 核爆白屏：全屏白幕（峰值/衰减由 ScreenFlash 单例算，这里只管铺满窗口）
    sf::RectangleShape    m_flashRect;

    // ── 关卡文字 ──
    // m_levelStepText 画当前教学步骤；m_endPanel 画结算面板（右下大斜切 + 飞入）。
    TextRender            m_levelStepText;
    LevelEndPanel         m_endPanel;

    // ── FPS 统计（20 帧环形缓冲区）──
    sf::Clock m_fpsClock;         // 真实帧时间（含渲染耗时）
    float m_dtRing[20] = {};
    float m_dtSum = 0.f;
    int   m_ringIdx = 0;
    int   m_ringCount = 0;
    float m_fps = 0.f;

    // ── 预计算鼠标坐标（每帧一次，避免 OS 重复查询）──
    sf::Vector2f m_mouseWorld;  // 游戏世界坐标

    // ── 内部方法 ──
    void initWorld();
    void destroyWorld();
    void rebuildUiView();  // 全窗 uiView（UI 坐标 = 窗口像素）+ 重建模糊 RT
    void updateEntities(float deltaTime);
    void detonateBeamNukes();  // 空格：引爆己方驾束核弹（当前位置空爆）
    void captureLevelResult(); // 终局采样：双方甲片/模块战损 + 弹药消耗 + 用时，一局一次
    void cleanupDeadEntities();
    static float getDist(sf::Vector2f a, sf::Vector2f b);
};
