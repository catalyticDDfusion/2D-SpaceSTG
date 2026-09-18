#include "PlayingState.h"
#include "../world/music.h"
#include "Utility.h"
#include "GameSettings.h"
#include "../world/effects.h"
#include "../world/EntityCleanup.h"
#include "../world/FireControl.h"
#include "../world/ScreenFlash.h"
#include "../system/armor/ArmorSystem.h"
#include "../shipyard/ShipConfigIO.h"
#include "../shipyard/ShipHardware.h"
#include "../levels/LevelDef.h"
#include <cmath>
#include <algorithm>
#include <array>
#include <iostream>
#include <string>
#include <cstdio>

namespace {

// ── 按文件名 key 加载一份舰船文档（玩家/敌舰共用）──
// doc 必须由调用方长期持有：cfg 内的 const char*（层名/弹种名）指向 doc.strings，
// 局部 doc 会在函数返回时销毁 → 悬空（A2）。
bool loadShipDoc(ShipConfigIO::ShipDocument& doc, const char* shipFile) {
    std::string p = ShipConfigIO::findShipFile(shipFile);
    std::string ioErr;
    if (!p.empty() && ShipConfigIO::load(doc, p, &ioErr)) return true;

    std::cerr << "[ShipConfigIO] ship load failed: " << shipFile
              << (p.empty() ? std::string(": not found in data/ships, assets/ships, ../data/ships")
                            : ": " + ioErr) << "\n";
    return false;
}

}  // namespace

// ============================================================
// 构造
// ============================================================

PlayingState::PlayingState() {
    m_levelStepText.setText("");        // 文字每帧由当前教学步骤填入，见 PlayingRenderer
    m_levelStepText.setCharacterSize(28);
    m_levelStepText.setColor(sf::Color(200, 230, 255, 235));
}

float PlayingState::getDist(sf::Vector2f a, sf::Vector2f b) {
    float dx = a.x - b.x;
    float dy = a.y - b.y;
    return std::sqrt(dx * dx + dy * dy);
}

// ============================================================
// 生命周期
// ============================================================

void PlayingState::onEnter() {
    initWorld();
}

void PlayingState::onExit() {
    destroyWorld();
}

// ============================================================
// initWorld — 世界装配：绑定关卡 → 造玩家 → 造敌舰 → 对视图/UI 布局
// ============================================================

void PlayingState::initWorld() {
    destroyWorld();

    // 新一局清空全局批次计数（防跨会话泄漏的计数压制拦截）
    FireControl::resetGlobalBatches();

    const Levels::LevelDef* level = Levels::findLevel(m_levelId);
    if (!level) {
        std::cerr << "[Level] unknown level id: " << m_levelId << "\n";
        return;
    }

    // 本局生命周期（锁存 / 用时 / 余韵 / 定格 / 结算数据）绑定本关并清零。
    // level 指向进程级 static 表，存活期覆盖本状态，可安全持有裸指针。
    m_level.begin(*level);

    spawnPlayer(*level);
    spawnEnemies(*level);

    m_camera.reset(m_world.player->getPosition());

    rebuildUiView();
    if (m_window) m_ui.layoutForWindow(*m_window);

    // 面板回调发生在 handleEvent 内、本状态必然存活，故可直接捕获 this。
    m_endPanel.setOnReturnToMenu([this]() {
        if (m_onQuitToMenu) m_onQuitToMenu();
    });
}

// ============================================================
// spawnPlayer — 按关卡表的玩家条目造出玩家舰
// ============================================================

void PlayingState::spawnPlayer(const Levels::LevelDef& level) {
    // 文档为成员持有 —— 理由见 loadShipDoc。加载失败也照常构造（用默认 cfg）。
    loadShipDoc(m_world.playerCfgDoc, level.player.shipFile);
    const ShipConfigIO::ShipDocument& playerDoc = m_world.playerCfgDoc;

    m_world.player = std::make_unique<ShipPlayer>(
        playerDoc.cfg, level.player.pos, level.player.vel);

    // 构造后立刻设：装甲位姿与渲染枢轴都由 angle 推导
    m_world.player->setSpawnAngle(level.player.angleDeg);

    m_world.player->setBloom(&m_bloom);
    m_world.player->setParticles(&m_particles);
    // 玩家尾焰(JetExhaust)的敌舰遮挡列表：地址由 PhysicsStep 每帧重建
    m_world.player->m_propulsion.setExhaustOccluders(&m_physics.exhaustOccluders());

    // 核爆白屏的观察点（首帧就位；之后每帧由 update 跟随玩家）
    ScreenFlash::getInstance().setObserver(m_world.player->getPosition());

    // ★ 反应堆热启必须放在 ShipPlayer 构造【之后】：构造链里的
    //   m_propulsion.init() 会把引擎置回 SHUTDOWN，先设会被它盖掉。
    //   开启后跳过 STARTUP 冷堆爬升，首帧就是 FLANK 档满功率推力与尾焰。
    if (level.init.reactorHotStart)
        m_world.player->m_propulsion.cmdHotFlank();

    m_playerCmd.bindCapabilities(m_world.player->getCapabilities());
    m_playerCmd.setControl(playerDoc.cfg.control);
}

// ============================================================
// spawnEnemies — 按关卡表的敌人条目造出编队（空表 = 空场）
// ============================================================

void PlayingState::spawnEnemies(const Levels::LevelDef& level) {
    // 每条敌舰一份文档：不同 prefab 的字符串各归自己的 strings 池。
    // ★ 必须先定容再 load —— 此后不再扩容，strings(deque) 元素地址才稳定；
    //   敌舰存续期间本 vector 必须存活（Gun/Ciws/Magazine 拷贝了这些指针）。
    m_world.enemies.clear();
    m_world.enemyCfgDocs.clear();
    m_world.enemyCfgDocs.resize(level.enemies.size());
    for (std::size_t i = 0; i < level.enemies.size(); ++i) {
        const Levels::LevelSpawn& spawn = level.enemies[i];
        ShipConfigIO::ShipDocument& doc = m_world.enemyCfgDocs[i];
        if (!loadShipDoc(doc, spawn.shipFile)) continue;   // 加载失败 → 不生成该舰

        m_world.enemies.emplace_back(doc.cfg, spawn.pos, spawn.vel);
        // ★ 必须在 ctor 之后再设：敌舰 ctor 末尾已 sync 过一次，不重设则不生效
        m_world.enemies.back().setSpawnAngle(spawn.angleDeg);
        // 敌舰火控锁定玩家 —— ASM 投送的目标来源（triggerASM 要求 m_lockedShip）。
        // 玩家死亡只变残骸不 erase，指针长期有效；玩家死后 triggerASM 由 isDead 自行拦下。
        m_world.enemies.back().fireControl().lockShip(m_world.player.get());
    }

    // 先绑首舰，保证首帧 update 的按舰重绑之前已有有效能力集。
    if (!m_world.enemies.empty())
        m_enemyCmd.bindCapabilities(m_world.enemies.front().getCapabilities());
}

void PlayingState::destroyWorld() {
    if (m_world.player) {
        if (m_world.player->m_thrustHandle >= 0) {
            SoundEffectPlayer::getInstance().stopLooped(m_world.player->m_thrustHandle);
        }
        m_world.player.reset();
    }
    m_world.enemies.clear();
    m_world.bullets.clear();
    m_world.fragments.clear();
    m_world.missiles.clear();
    m_world.bulletId = 0;

    SoundEffectPlayer::getInstance().stopAllEffect();
}

// ============================================================
// rebuildUiView — 窗口尺寸变化：相机视图对齐 + 重置模糊 RT
// ============================================================
// 两个 view 的尺寸归 Camera 管，此处只转调；模糊 RT 归各渲染器自己，
// 分辨率要跟着窗口走，故在这里重建。

void PlayingState::rebuildUiView() {
    if (!m_window) return;

    m_camera.onWindowResized(m_window->getSize());
    m_simpleExhaust.resetRT();
    m_bloom.resetRT();
}

// ============================================================
// 事件处理
// ============================================================

void PlayingState::handleEvent(const sf::Event& event, sf::RenderWindow& window) {
    // ★ 窗口拉伸必须【最先处理、且不受定格早退影响】：结算定格期间 update() 会早退，
    //   相机两个 view 的尺寸若不在这里刷新就会停在旧尺寸 → 面板与 HUD 被拉伸。
    if (event.is<sf::Event::Resized>()) {
        rebuildUiView();
        m_ui.layoutForWindow(window);
        m_endPanel.layoutForWindow(window);
    }

    // 结算定格：Esc / 面板 Return to Menu → 回主菜单；其余事件转发给结算面板
    if (m_level.frozen()) {
        if (event.is<sf::Event::KeyPressed>()) {
            const auto& key = event.getIf<sf::Event::KeyPressed>();
            if (key->code == sf::Keyboard::Key::Escape && m_onQuitToMenu) {
                m_onQuitToMenu();
                return;
            }
        }
        m_endPanel.handleEvent(event, window);
        return;
    }

    // Esc → 暂停。★ 循环音先停再切栈：切栈后本状态可能已被 pop，
    //   而 m_thrustHandle 是玩家的成员，届时无法再访问。
    if (event.is<sf::Event::KeyPressed>()) {
        const auto& key = event.getIf<sf::Event::KeyPressed>();
        if (key->code == sf::Keyboard::Key::Escape && m_onPause) {
            MusicPlayer::getInstance().pause();
            if (m_world.player && m_world.player->m_thrustHandle >= 0) {
                SoundEffectPlayer::getInstance().stopLooped(m_world.player->m_thrustHandle);
                m_world.player->m_thrustHandle = -1;
            }
            m_onPause();
            return;
        }
    }

    if (const auto* mw = event.getIf<sf::Event::MouseWheelScrolled>()) {
        if (mw->wheel == sf::Mouse::Wheel::Vertical)
            m_camera.zoomBy((mw->delta > 0) ? 0.9f : 1.1f);   // 限幅在 Camera 内
    }

    // ★ 右键锁定/解锁敌舰；左键是开火（PlayerCmd::buildGunCmd 读 mouseLeft），
    //   两者不再抢同一个键。命中缓存由渲染器在绘制时建立，故问它。
    if (const auto* mb = event.getIf<sf::Event::MouseButtonPressed>()) {
        if (mb->button == sf::Mouse::Button::Right && m_world.player && !m_world.player->isDead()) {
            Body* clicked = m_renderer.hitTest(sf::Vector2i(mb->position.x, mb->position.y));
            if (clicked && !clicked->isDead()) {
                m_world.player->fireControl().lockShip(clicked);
            }
        }
    }

    // 转发给 UI（切到 UI view 确保按钮坐标映射正确）
    {
        sf::View prevView = window.getView();
        window.setView(m_camera.uiView());
        m_ui.handleEvent(event, window);
        window.setView(prevView);
    }
}

// ============================================================
// 更新
// ============================================================

void PlayingState::update(float deltaTime) {
    if (!m_world.player) return;

    // 核爆白屏的观察点 = 玩家位置（峰值在引爆瞬间取用）。
    // 白幕的时间轴在 ScreenFlash 内部走墙上时钟，这里不推进 ——
    // 所以暂停 / 结算定格时白幕也能正常散尽。
    ScreenFlash::getInstance().setObserver(m_world.player->getPosition());

    // ★ 结算定格：世界整体停摆 —— 不采输入、不积分、不推进判定、不刷 HUD。
    //   render 每帧照常跑（面板就是它画的），状态全部停在定格那一刻。
    if (m_level.frozen()) {
        m_endPanel.update(deltaTime);   // 世界停摆，但仍推进面板飞入动画
        return;
    }

    // 1. 采集输入（鼠标像素用于相机 look-ahead 与瞄准）
    InputSnapshot input = InputSnapshot::capture(deltaTime, *m_window);

    // 相机跟随。★ look-ahead 阻尼偏移每帧只在这里推进一次 —— update 后段与 render
    //   只做对准（Camera::snapTo），再推进一次偏移会翻倍。
    if (m_window) {
        m_camera.update(m_world.player->getPosition(), deltaTime,
                        m_window->getSize(), input.mousePixel);
        m_window->setView(m_camera.worldView());
    }

    std::vector<UICommand> uiCmds = m_ui.getCommandQueue().drain();

    // ★ 鼠标世界坐标用【积分前】的相机中心，只喂下面 setNukeAim 这类前置消费者；
    //   炮塔瞄准与绘制要用积分后的第二次换算，见下方重算。
    m_mouseWorld = m_window->mapPixelToCoords(input.mousePixel, m_camera.worldView());

    // 2. PlayerCmd 生成 ShipCommand
    ShipCommand playerCmd = m_playerCmd.build(input, uiCmds);

    // 鼠标制导核弹的驾束指向点
    m_world.player->fireControl().setNukeAim(m_mouseWorld);

    // 锁定目标死亡 → 自动解锁
    {
        Body* locked = m_world.player->fireControl().lockedShip();
        if (locked && locked->isDead()) {
            m_world.player->fireControl().unlockShip();
        }
    }

    // 主炮瞄准: 玩家 = 火控开 + mode0(直指鼠标, 无预瞄)。
    // gun.fire(扣扳机) 已由 PlayerCmd.buildGunCmd 从 mouseLeft 填入。
    // ★ aimPos 不在此填 —— 此刻的 m_mouseWorld 由积分前的相机算出，与开火时的
    //   hullOrigin()(积分后) 差一整帧位移，见下方重算。
    playerCmd.gun.fireControl = true;
    playerCmd.gun.mode        = 0;

    // 3. 玩家: 存活 → 设状态→物理积分→开火; 死亡 → 残骸(停指令/开火, 仍跑物理→惯性漂移)
    std::vector<TelemetrySnapshot::Feedback> results;
    if (m_world.player->isDead()) {
        m_world.player->becomeWreck();                 // 玩家死亡 → 残骸 (ownerType -1)
        if (m_world.player->m_thrustHandle != -1) {    // 尸体不再推进 → 停加力循环音
            SoundEffectPlayer::getInstance().stopLooped(m_world.player->m_thrustHandle);
            m_world.player->m_thrustHandle = -1;
        }
    }
    if (!m_world.player->isWreck()) {
        results = m_world.player->executeCommand(playerCmd, deltaTime);
    }
    m_world.player->updatePhysics(deltaTime);          // 残骸也积分（内部已关掉执行部分）

    // ★ 物理后重算鼠标世界点：换算基准必须与本帧 render 的对准同源，否则 gun.aimPos
    //   与绘制/准星不在同一坐标系。两者都是【积分后的船体位置 + 本帧已推进的偏移】——
    //   偏移只影响视野的柔和平移，船体位置必须用最新值，否则 v·dt 的一帧位移
    //   会让炮管追不上鼠标。
    m_camera.snapTo(m_world.player->getPosition());
    m_mouseWorld = m_window->mapPixelToCoords(input.mousePixel, m_camera.worldView());
    playerCmd.gun.aimPos = m_mouseWorld;

    if (!m_world.player->isWreck()) {
        auto fireRes = m_world.player->fireWeapons(
            playerCmd, deltaTime, m_world.bullets, m_world.missiles, m_world.bulletId);
        results.insert(results.end(), fireRes.begin(), fireRes.end());
    }

    // 4. 敌人: EnemyCmd → 设状态 → 物理积分 → 开火; 死亡(残骸) → 只积分(惯性漂移/自转)
    for (auto& enemy : m_world.enemies) {
        if (enemy.isDead()) {
            enemy.updatePhysics(deltaTime);   // 尾段=integrateFrame, 无推力/控制力矩
            continue;
        }

        enemy.setParticles(&m_particles);
        enemy.setExhaustRenderer(&m_simpleExhaust);

        m_enemyCmd.bindCapabilities(enemy.getCapabilities());
        TelemetrySnapshot selfSnap = enemy.snapshot();
        ShipCommand enemyCmd = m_enemyCmd.build(
            selfSnap,
            m_world.player->getPosition(),
            m_world.player->getVelocity(),
            deltaTime,
            enemy.enemyNavParams);

        enemy.executeCommand(enemyCmd, deltaTime);
        enemy.updatePhysics(deltaTime);
        enemy.fireWeapons(enemyCmd, deltaTime, m_world.bullets, m_world.missiles, m_world.bulletId);
    }

    // 引擎限幅回读：将衰减后的 k 同步回 PlayerCmd
    m_playerCmd.syncAfterburner(m_world.player->cmdAfterburner());

    // 一帧模拟（弹道 → 碰撞 → 积分 → 核弹 → 尾焰）。段内顺序即契约，见 world/PhysicsStep.h
    m_physics.step(m_world, m_particles, m_simpleExhaust, m_impingement, deltaTime);

    // 帧末回收。★ 位置是契约：物理之后、关卡判定与遥测之前 ——
    //   判定读到的存活数必须是本帧最终值。见 world/EntityCleanup.h
    entityCleanup::run(m_world);

    // ── FPS 统计（20 帧环形缓冲区）──
    // 用真实帧时间（含渲染耗时）而非被 cap 的模拟 dt：低帧率不失真、首帧不除零
    {
        float realDt = m_fpsClock.restart().asSeconds();
        if (realDt > 0.5f) realDt = 0.5f;       // 暂停/失焦保护
        if (realDt <= 0.f) realDt = 0.001f;     // 防除零
        m_dtSum += realDt - m_dtRing[m_ringIdx];
        m_dtRing[m_ringIdx] = realDt;
        m_ringIdx = (m_ringIdx + 1) % 20;
        if (m_ringCount < 20) m_ringCount++;
        m_fps = 1.f / (m_dtSum / static_cast<float>(m_ringCount));
        m_ui.setFPS(m_fps);
    }

    // ── UI ──
    TelemetrySnapshot snap = m_world.player->snapshot();
    snap.lastFeedbacks = results;
    // 判定器只吃快照，故存活敌舰数（残骸不计）在此补写。
    // 已在上面跑完 entityCleanup::run —— 死亡的敌舰此处必已标 isDead。
    snap.aliveEnemies = 0;
    for (const ShipEnemy& e : m_world.enemies) {
        if (!e.isDead()) ++snap.aliveEnemies;
    }
    // 死目标不会残留在这里：entityCleanup::run 已把锁定清成 nullptr
    // （敌舰转残骸时同步解锁），故此处无需再判 isDead()。
    snap.hasLockTarget = (m_world.player->fireControl().lockedShip() != nullptr);
    m_ui.update(deltaTime, snap);

    // ── 关卡推进（并行双轨 + 结束判定 + 用时累计 + 余韵倒计时）──
    // 放在 snap 之后：判定器只吃这一份快照，不再额外 snapshot() 一次。
    const Levels::LevelSession::Tick tick =
        m_level.tick(deltaTime, snap, m_world.player->isDead());

    // 本帧刚结束 → 采样结算数据（读实体装甲，故留在本状态；见 captureLevelResult）
    if (tick.justFinished)
        captureLevelResult();

    // 余韵走完 → 定格，同时弹出结算面板（数据已在结束帧采好）
    if (tick.justFroze) {
        if (m_window) m_endPanel.layoutForWindow(*m_window);
        m_endPanel.show(m_level.result(), m_level.playerLost());
    }
}

// ============================================================
// captureLevelResult — 终局采样（一局一次，之后冻结）
// ============================================================
// ★ 取数留在本状态：采样要读舰船的 ArmorSystem / ShipHardware，
//   LevelSession 不认识任何实体，故只由它定"什么时候采"，由本函数采。

void PlayingState::captureLevelResult() {
    // ── 玩家一方（1 艘）──
    // 玩家死了也照采：becomeWreck 只把 ownerType 改成 −1，装甲几何完整保留。
    Levels::SideStats player;
    if (m_world.player)
        player = Levels::sampleSide(m_world.player->armor, m_world.player->hardware());

    // ── 敌方一方（多艘累加）──
    // entityCleanup::run 已把死舰转残骸（不 erase），故此处遍历到的含残骸；
    // 残骸的总甲片数即"敌军原有总数"，被打掉的部分记为不存活 —— 正是要的口径。
    Levels::SideStats enemy;
    for (const ShipEnemy& e : m_world.enemies)
        Levels::accumulate(enemy, Levels::sampleSide(e.armor, e.hardware()));

    m_level.finish(m_levelId, player, enemy);
}

// ============================================================
// render — 转调渲染器
// ============================================================
// 全部绘制都在 world/PlayingRenderer 里（含层序契约与两个坐标系的分界）。
// 本状态只把【本帧的世界 + 相机 + 绘制要用的外部系统】递过去。

void PlayingState::render(sf::RenderWindow& window) {
    RenderSystems fx{m_bloom, m_particles, m_simpleExhaust, m_impingement,
                     m_ui, m_endPanel, m_levelStepText, m_mouseWorld};
    m_renderer.draw(window, m_camera, m_world, m_level, fx);
}
