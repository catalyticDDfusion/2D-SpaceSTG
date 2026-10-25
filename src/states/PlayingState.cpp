#include "PlayingState.h"
#include "../world/music.h"
#include "Utility.h"
#include "GameSettings.h"
#include "TimeScale.h"
#include "Constants.h"
#include "../world/effects.h"
#include "../world/EntityCleanup.h"
#include "../world/FireControl.h"
#include "../world/ScreenFlash.h"
#include "../fleet/EnemyFleetCommander.h"
#include "../system/armor/ArmorSystem.h"
#include "../core/Palette.h"   // 配色真源
#include "../ui/UiTheme.h"     // 结算面板的逻辑画布坐标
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

// 主炮自瞄：光标屏幕半径（像素）。只影响主炮 aimPos，不影响导弹/核弹/准星。
constexpr float kAutoAimRadiusPx = 80.f;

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

// ── 中键测试炮（甲弹对抗调试）：从鼠标位置朝玩家当前位置直射一枚纯动能弹 ──
// 换尺寸/初速/材料只改这里。
// ★ owner 必须 ≠ 0：宽相按 owner 分侧（SolidImpact.cpp:302 的 playerBulletFilter），
//   owner==0 的弹只拿去测敌舰装甲，碰不到玩家自己的甲 —— 会直接穿过去。
//   所以测试弹算敌方的（1）。
constexpr int   kTestShotOwner     = 1;
constexpr float kTestShotRadius_m  = 0.03f;      // 弹芯半径 (Ø6cm)
constexpr float kTestShotLength_m  = 0.03f;    // 弹芯长度 (m)
constexpr float kTestShotSpeed_mps = 6000.f;    // 初速 (m/s)
constexpr float kTestShotLife_s    = 6.f;        // 寿命 (s)
const Material* kTestShotMaterial  = &Materials::STEEL;

// ── F 单步（调试）的固定步长 ──
// 单步放行的那一帧强制用这个 dt（而非真实帧 dt）⇒ 每次步进的物理量恒定、可复现。
// ★ update 与 updateKinematics 必须同值，否则位姿推进步长与物理步长不一致。
constexpr float kStepDt_s = 1.f / 96000.f;

}  // namespace


PlayingState::PlayingState() {
    m_levelStepText.setText("");        // 文字每帧由当前教学步骤填入，见 PlayingRenderer
    m_levelStepText.setCharacterSize(28);
    m_levelStepText.setColor(Palette::alpha(Palette::LEVEL_TARGET, 235));
}

// ============================================================
// 生命周期
// ============================================================

void PlayingState::onEnter() {
    TimeScale::getInstance().reset();   // 每局从 1x 开始
    initWorld();
}

void PlayingState::onExit() {
    destroyWorld();
}


void PlayingState::initWorld() {
    destroyWorld();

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
    if (!m_world.player) {
        std::cerr << "[Level] player ship unavailable; level aborted\n";
        return;
    }

    spawnEnemies(*level);

    m_enemyFleets.setCommander(std::make_unique<EnemyFleetCommander>());

    m_camera.reset(m_world.player->getPosition());

    rebuildUiView();
    if (m_window) m_ui.layoutForWindow(*m_window);

    m_endPanel.setOnReturnToMenu([this]() {
        if (m_onQuitToMenu) m_onQuitToMenu();
    });
}


bool PlayingState::spawnPlayer(const Levels::LevelDef& level) {
    if (!loadShipDoc(m_world.playerCfgDoc, level.player.shipFile))
        return false;
    const ShipConfigIO::ShipDocument& playerDoc = m_world.playerCfgDoc;

    m_world.player = std::make_unique<ShipPlayer>(
        playerDoc.cfg, level.player.pos, level.player.vel);

    m_world.player->setSpawnAngle(level.player.angleDeg);

    m_world.player->setBloom(&m_bloom);
    m_world.player->setExhaustRenderer(&m_simpleExhaust);
    m_world.player->m_propulsion.setExhaustOccluders(&m_physics.exhaustOccluders());

    ScreenFlash::getInstance().setObserver(m_world.player->getPosition());

    // ★ 反应堆热启必须放在 ShipPlayer 构造【之后】：构造链里的
    //   m_propulsion.init() 会把引擎置回 SHUTDOWN，先设会被它盖掉。
    //   开启后跳过 STARTUP 冷堆爬升，首帧就是 FLANK 档满功率推力与尾焰。
    if (level.init.reactorHotStart)
        m_world.player->m_propulsion.cmdHotFlank();

    m_playerCmd.bindCapabilities(m_world.player->getCapabilities());
    m_playerCmd.setControl(playerDoc.cfg.control);
    return true;
}


void PlayingState::spawnEnemies(const Levels::LevelDef& level) {
    // 每条敌舰一份文档：不同 prefab 的字符串各归自己的 strings 池。
    // ★ 必须先定容再 load —— 此后不再扩容，strings(deque) 元素地址才稳定；
    //   敌舰存续期间本 vector 必须存活（Gun/Ciws/Magazine 拷贝了这些指针）。
    m_world.enemies.clear();
    m_world.enemyCfgDocs.clear();
    m_world.enemyCfgDocs.resize(level.enemies.size());

    m_enemyFleets.clear();
    for (const Levels::LevelFleet& lf : level.fleets)
        m_enemyFleets.addFleet(lf.id, lf.role);

    for (std::size_t i = 0; i < level.enemies.size(); ++i) {
        const Levels::LevelSpawn& spawn = level.enemies[i];
        ShipConfigIO::ShipDocument& doc = m_world.enemyCfgDocs[i];
        if (!loadShipDoc(doc, spawn.shipFile)) continue;   // 加载失败 → 不生成该舰

        m_world.enemies.emplace_back(doc.cfg, spawn.pos, spawn.vel);
        // ★ 必须在 ctor 之后再设：敌舰 ctor 末尾已 sync 过一次，不重设则不生效
        m_world.enemies.back().setSpawnAngle(spawn.angleDeg);
        m_world.enemies.back().fireControl().lockShip(m_world.player.get());

        if (spawn.fleetId >= 0) {
            const int enemyIndex = static_cast<int>(m_world.enemies.size()) - 1;
            if (Fleet* fleet = m_enemyFleets.findFleet(spawn.fleetId))
                fleet->addMember(enemyIndex);
            else
                std::cerr << "[Fleet] unknown fleetId " << spawn.fleetId
                          << " on enemy " << i << "\n";
        }
    }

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

    m_enemyFleets.clear();   // 舰队编组随世界重建清空（决策者保留）

    SoundEffectPlayer::getInstance().stopAllEffect();
}


void PlayingState::rebuildUiView() {
    if (!m_window) return;

    m_camera.onWindowResized(m_window->getSize());
    m_simpleExhaust.resetRT();
    m_bloom.resetRT();
}


void PlayingState::handleEvent(const sf::Event& event, sf::RenderWindow& window) {
    // ★ 窗口拉伸必须【最先处理、且不受定格早退影响】：结算定格期间 update() 会早退，
    //   相机两个 view 的尺寸若不在这里刷新就会停在旧尺寸 → 面板与 HUD 被拉伸。
    if (event.is<sf::Event::Resized>()) {
        rebuildUiView();
        m_ui.layoutForWindow(window);
        m_endPanel.layoutForWindow(window);
    }
    // 失焦期间 MouseButtonReleased 会被 Game::run 丢弃；回到前台时清掉捕获，
    // 避免恢复后的第一次点击被 UI 吞掉。
    if (event.is<sf::Event::FocusGained>()) m_uiMouseCaptured = false;

    if (m_level.frozen()) {
        if (event.is<sf::Event::KeyPressed>()) {
            const auto& key = event.getIf<sf::Event::KeyPressed>();
            if (key->code == sf::Keyboard::Key::Escape && m_onQuitToMenu) {
                m_onQuitToMenu();
                return;
            }
        }
        sf::View prev = window.getView();
        window.setView(UiTheme::canvasView(window));
        m_endPanel.handleEvent(event, window);
        window.setView(prev);
        return;
    }

    // Alt 自瞄：只在按下沿切换，忽略按住产生的重复 KeyPressed；松开后才允许下一次切换。
    if (const auto* key = event.getIf<sf::Event::KeyReleased>()) {
        if (key->code == sf::Keyboard::Key::LAlt ||
            key->code == sf::Keyboard::Key::RAlt) {
            m_altHeld = false;
        }
        if (key->code == sf::Keyboard::Key::Tab) m_tabHeld = false;
    }

    // Esc → 暂停。★ 循环音先停再切栈：切栈后本状态可能已被 pop，
    //   而 m_thrustHandle 是玩家的成员，届时无法再访问。
    if (event.is<sf::Event::KeyPressed>()) {
        const auto& key = event.getIf<sf::Event::KeyPressed>();
        if (key->code == sf::Keyboard::Key::F1) {
            m_playerInvincible = !m_playerInvincible;
            std::cout << "[Cheat] player invincible = "
                      << (m_playerInvincible ? "ON" : "OFF") << "\n";
        }
        if (key->code == sf::Keyboard::Key::T) {
            TimeScale::getInstance().cycle();
            std::cout << "[TimeScale] x" << TimeScale::getInstance().steps() << "\n";
        }
        if (key->code == sf::Keyboard::Key::F2) {
            m_showUi = !m_showUi;
            std::cout << "[UI] " << (m_showUi ? "ON" : "OFF") << "\n";
        }
        if (key->code == sf::Keyboard::Key::F3) {
            m_debugNav = !m_debugNav;
            std::cout << "[Nav] debug print " << (m_debugNav ? "ON" : "OFF") << "\n";
        }
        if ((key->code == sf::Keyboard::Key::LAlt ||
             key->code == sf::Keyboard::Key::RAlt) && !m_altHeld) {
            m_altHeld = true;
            m_autoAim = !m_autoAim;
        }
        if (key->scancode == sf::Keyboard::Scancode::CapsLock) m_camera.toggleLookAhead();
        if (key->code == sf::Keyboard::Key::Tab) m_tabHeld = true;
        if (key->code == sf::Keyboard::Key::F) {
            if (!m_stepMode) m_stepMode = true;
            else             m_stepPending = true;
            std::cout << "[Step] " << (m_stepPending ? "step" : "frozen") << "\n";
        }
        if (key->code == sf::Keyboard::Key::Enter) {
            if (m_stepMode) std::cout << "[Step] resume\n";
            m_stepMode    = false;
            m_stepPending = false;
        }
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

    if (const auto* mr = event.getIf<sf::Event::MouseButtonReleased>()) {
        if (mr->button == sf::Mouse::Button::Left) m_uiMouseCaptured = false;
    }

    {
        sf::View prevView = window.getView();
        window.setView(m_camera.uiView());
        const bool uiUsed = m_ui.handleEvent(event, window);
        window.setView(prevView);

        if (uiUsed) {
            if (const auto* mb = event.getIf<sf::Event::MouseButtonPressed>())
                if (mb->button == sf::Mouse::Button::Left) m_uiMouseCaptured = true;
        }
    }

    if (!m_uiMouseCaptured) {
        if (const auto* mb = event.getIf<sf::Event::MouseButtonPressed>()) {
            // 右键选中敌舰：小地图方框内只查小地图标记，否则退回主视图命中（命中即锁定/解锁）
            if (mb->button == sf::Mouse::Button::Right && m_world.player && !m_world.player->isDead()) {
                const sf::Vector2i px(mb->position.x, mb->position.y);
                Body* clicked = nullptr;
                if (m_renderer.capturesMinimap(px)) {
                    const int idx = m_renderer.minimapHitTest(px);
                    if (idx >= 0) {
                        auto it = m_world.enemies.begin();
                        for (int k = 0; k < idx && it != m_world.enemies.end(); ++k) ++it;
                        if (it != m_world.enemies.end()) clicked = &*it;
                    }
                } else {
                    clicked = m_renderer.hitTest(px);
                }
                if (clicked && !clicked->isDead()) {
                    m_world.player->fireControl().lockShip(clicked);
                }
            }
            // 中键：调试测试炮 —— 此处就把发射点换算成世界坐标，
            //   真正的生成在 update 的物理阶段之前（好让它在同一 tick 就参与碰撞）。
            if (mb->button == sf::Mouse::Button::Middle && m_world.player
                && !m_world.player->isDead() && m_window) {
                m_testShot    = true;
                m_testShotPos = m_window->mapPixelToCoords(mb->position, m_camera.worldView());
            }
            if (mb->button == sf::Mouse::Button::Left) {
                const sf::Vector2i px(mb->position.x, mb->position.y);
                if (m_renderer.minimapClick(px)) {
                    m_uiMouseCaptured = true;
                } else if (m_renderer.toggleReadout(px)) {
                    m_uiMouseCaptured = true;
                }
            }
        }
    }
}


void PlayingState::update(float deltaTime) {
    if (!m_world.player) return;
    if (!m_window) return;

    // 真实帧 dt（Game 已限幅）；单步模式会把 deltaTime 改成固定步长，
    // FPS 仍要用真实帧时间，故先留一份。
    const float frameDt = deltaTime;

    m_stepApply   = !m_stepMode || m_stepPending;
    m_stepPending = false;
    if (!m_stepApply) return;
    if (m_stepMode) deltaTime = kStepDt_s;

    ScreenFlash::getInstance().setObserver(m_world.player->getPosition());

    {
        const sf::Vector2f trailRef = m_world.player->getPosition();
        for (auto& b : m_world.bullets)   b.setTrailOrigin(trailRef);
        for (auto& f : m_world.fragments) f.setTrailOrigin(trailRef);
    }

    // ★ 结算定格：世界整体停摆 —— 不采输入、不积分、不推进判定、不刷 HUD。
    //   render 每帧照常跑（面板就是它画的），状态全部停在定格那一刻。
    if (m_level.frozen()) {
        m_endPanel.update(deltaTime);   // 世界停摆，但仍推进面板飞入动画
        return;
    }


    // 1. 采集输入（鼠标像素用于相机 look-ahead 与瞄准）
    InputSnapshot input = InputSnapshot::capture(deltaTime, *m_window);
    input.mouseLeft = input.mouseLeft && !m_uiMouseCaptured;

    // 相机跟随。★ look-ahead 阻尼偏移每 tick 只在这里推进一次（本 tick 唯一一次）；
    //   此后只是 setView 使用它 —— 位姿推进在 render 之后，故不再需要“绘制前再对准”。
    m_camera.update(m_world.player->getPosition(), deltaTime,
                    m_window->getSize(), input.mousePixel);
    m_window->setView(m_camera.worldView());

    std::vector<UICommand> uiCmds = m_ui.getCommandQueue().drain();

    // 鼠标世界坐标：本 tick 只换算一次，供 setNukeAim / gun.aimPos / 预瞄框 / 准星共用
    //   —— 相机与本帧渲染读的是同一状态，不需要（也不允许）第二次换算。
    m_mouseWorld = m_window->mapPixelToCoords(input.mousePixel, m_camera.worldView());

    // 2. PlayerCmd 生成 ShipCommand
    ShipCommand playerCmd = m_playerCmd.build(input, uiCmds);

    m_world.player->fireControl().setNukeAim(m_mouseWorld);

    // 主炮辅助瞄准：每帧在光标屏幕半径内重新选目标；没目标只回退鼠标直射，
    // autoAIM 开关保持（不因丢目标自动关闭）。
    Body* autoTarget = nullptr;
    if (m_autoAim) {
        const float r2 = kAutoAimRadiusPx * kAutoAimRadiusPx;
        auto screenD2 = [&](const Body& b) {
            const sf::Vector2i sp = m_window->mapCoordsToPixel(
                b.getPosition(), m_camera.worldView());
            const float dx = static_cast<float>(sp.x - input.mousePixel.x);
            const float dy = static_cast<float>(sp.y - input.mousePixel.y);
            return dx * dx + dy * dy;
        };

        Body* locked = m_world.player->fireControl().lockedShip();
        if (locked) {
            for (auto& e : m_world.enemies) {
                if (&e == locked) {
                    if (!e.isDead() && !e.isWreck() && screenD2(e) <= r2)
                        autoTarget = locked;
                    break;
                }
            }
        }
        if (!autoTarget) {
            float best = r2;
            for (auto& e : m_world.enemies) {
                if (e.isDead() || e.isWreck()) continue;
                const float d2 = screenD2(e);
                if (d2 <= best) { best = d2; autoTarget = &e; }
            }
        }
    }

    // 主炮瞄准: 玩家 = 火控开 + 直指鼠标 / 自瞄时 mode1(完整预瞄)。
    // gun.fire(扣扳机) 已由 PlayerCmd.buildGunCmd 从 mouseLeft 填入。
    playerCmd.gun.fireControl = true;
    if (m_autoAim && autoTarget) {
        playerCmd.gun.mode      = 1;
        playerCmd.gun.aimPos    = autoTarget->getPosition();
        playerCmd.gun.targetVel = autoTarget->getVelocity();
    } else {
        playerCmd.gun.mode      = 0;
        playerCmd.gun.aimPos    = m_mouseWorld;
        playerCmd.gun.targetVel = {};
    }
    // 3. 玩家: 存活 → 意图 → 物理阶段准备 → 开火; 死亡 → 残骸(停指令/开火)。
    //    残骸的位姿惯性漂移由帧末 updateKinematics 照常推进。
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
        m_world.player->prepareStep(deltaTime);
        auto fireRes = m_world.player->fireWeapons(
            playerCmd, deltaTime, m_world.bullets, m_world.missiles, m_world.bulletId);
        results.insert(results.end(), fireRes.begin(), fireRes.end());
    }

    // ── 中键测试炮：从鼠标位置朝玩家【当前位置】直射一枚纯动能弹（不预判）──
    //   放在玩家开火之后、物理阶段之前 ⇒ 本 tick 就参与碰撞判定。
    if (m_testShot) {
        m_testShot = false;
        const sf::Vector2f toPlayer = m_world.player->getPosition() - m_testShotPos;
        const float d2 = toPlayer.x * toPlayer.x + toPlayer.y * toPlayer.y;
        if (d2 > 1e-6f) {
            const sf::Vector2f dir = toPlayer / std::sqrt(d2);
            m_world.bullets.emplace_back(
                m_testShotPos, dir * kTestShotSpeed_mps,
                m_world.bulletId++, kTestShotMaterial,
                kTestShotRadius_m, kTestShotLength_m,
                kTestShotOwner, sf::Color::Yellow, kTestShotLife_s);
        }
    }

    {
        std::vector<FleetMemberInfo> members;
        members.reserve(m_world.enemies.size());
        for (auto& e : m_world.enemies) {
            FleetMemberInfo mi;
            mi.pos         = e.getPosition();
            mi.vel         = e.getVelocity();
            mi.alive       = !e.isDead();
            mi.canManeuver = e.canManeuver();
            members.push_back(mi);
        }
        const FleetWorld fw{m_world.player->getPosition(), m_world.player->getVelocity()};
        m_enemyFleets.update(members, fw, deltaTime);
    }

    // 4. 敌人: EnemyCmd → 意图 → 物理阶段准备 → 开火。
    //    残骸不执行（位姿漂移同样由帧末 updateKinematics 统一推进）。
    // ★ 用运行下标与舰队成员下标（= enemies 列表下标）对齐。
    {
        // 调试打印节流：每 0.5s 一次
        const bool dbgPrint = m_debugNav && m_debugNavTimer <= 0.f;
        if (m_debugNav) { m_debugNavTimer -= deltaTime; if (dbgPrint) m_debugNavTimer = 0.5f; }

        int enemyIndex = 0;
        for (auto& enemy : m_world.enemies) {
            if (enemy.isDead()) { ++enemyIndex; continue; }

            enemy.setExhaustRenderer(&m_simpleExhaust);

            // 阵位：隶属舰队 → 用舰队解算的；否则原地保持（不推进、仅对敌）
            const Station* st = m_enemyFleets.stationOf(enemyIndex);
            const Station holdStation{enemy.getPosition(), enemy.getVelocity(), sf::Vector2f(0.f, 0.f)};
            const Station& station = st ? *st : holdStation;

            m_enemyCmd.bindCapabilities(enemy.getCapabilities());
            TelemetrySnapshot selfSnap = enemy.snapshot();
            ShipCommand enemyCmd = m_enemyCmd.build(
                selfSnap,
                station,
                m_world.player->getPosition(),
                m_world.player->getVelocity(),
                deltaTime,
                enemy.shipAiState);

            if (dbgPrint) {
                std::cout << "[Nav] e" << enemyIndex
                          << " ang=" << selfSnap.angle
                          << " w=" << selfSnap.angularVelocity
                          << " sp=" << selfSnap.speed_mps
                          << " thr=" << enemy.shipAiState.currentThrottle
                          << " fuel=" << selfSnap.propellant_kg
                          << " aMax=" << selfSnap.maxAccel_mps2
                          << " aimDx=" << (enemyCmd.aimDirection.x - selfSnap.position.x)
                          << " aimDy=" << (enemyCmd.aimDirection.y - selfSnap.position.y)
                          << "\n";
            }

            enemy.executeCommand(enemyCmd, deltaTime);
            enemy.prepareStep(deltaTime);
            enemy.fireWeapons(enemyCmd, deltaTime, m_world.bullets, m_world.missiles, m_world.bulletId);

            ++enemyIndex;
        }
    }

    m_playerCmd.syncAfterburner(m_world.player->cmdAfterburner());

    // 物理阶段（弹道 → 碰撞 → 制导 → 核弹 → 尾焰）。段内顺序即契约，见 world/PhysicsStep.h
    m_physics.step(m_world, m_particles, m_simpleExhaust, m_impingement,
                   deltaTime, m_playerInvincible);

    // 物理阶段末回收（渲染前）。★ 位置是契约：物理之后、关卡判定与遥测之前 ——
    //   判定读到的存活数必须是本帧最终值；放在 render 之前，死物就不会多画一帧。
    //   见 world/EntityCleanup.h
    entityCleanup::run(m_world);

    // 曳光参考原点 = 玩家位姿 —— ★ 第二轮同步（物理后）：本帧新生成的投射物
    //   （玩家/敌舰开火、物理阶段的蜕皮/破片）没赶上函数开头那一轮。若不补，
    //   它们的第一段曳光会以 m_trailRef={0,0}（世界原点）记录 ⇒ 渲染时沿玩家
    //   速度方向少掉一个 dt 的位移 v_p·dt（表现为“曳光滞后 1dt”）。
    {
        const sf::Vector2f trailRef = m_world.player->getPosition();
        for (auto& b : m_world.bullets)   b.setTrailOrigin(trailRef);
        for (auto& f : m_world.fragments) f.setTrailOrigin(trailRef);
    }

    {
        float realDt = frameDt;
        if (realDt > 0.5f) realDt = 0.5f;       // 暂停/失焦保护
        if (realDt <= 0.f) realDt = 0.001f;     // 防除零
        m_dtSum += realDt - m_dtRing[m_ringIdx];
        m_dtRing[m_ringIdx] = realDt;
        m_ringIdx = (m_ringIdx + 1) % 20;
        if (m_ringCount < 20) m_ringCount++;
        m_fps = 1.f / (m_dtSum / static_cast<float>(m_ringCount));
        m_ui.setFPS(m_fps);
    }

    TelemetrySnapshot snap = m_world.player->snapshot();
    snap.lastFeedbacks = results;
    snap.aliveEnemies = 0;
    for (const ShipEnemy& e : m_world.enemies) {
        if (!e.isDead()) ++snap.aliveEnemies;
    }
    snap.hasLockTarget = (m_world.player->fireControl().lockedShip() != nullptr);
    snap.autoAim = m_autoAim;
    m_ui.update(deltaTime, snap);
    m_snap = snap;   // 供 render 用（小地图圆缘角度盘）

    const Levels::LevelSession::Tick tick =
        m_level.tick(deltaTime, snap, m_world.player->isDead());

    if (tick.justFinished)
        captureLevelResult();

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
// updateKinematics — 本 tick 末尾的运动学推进（位姿唯一写点）
// ============================================================
// ★ 本函数晚于 render 被调用，所以本帧的物理与本帧画面读到的永远是同一份状态。
// ★ 逐实体点名：新增可运动实体时必须在此补一行（已知代价：这是第 6 个“知道容器在哪”
//   的地方，等“战场”所有者那一批一并还账）。
// ★ 定格时不推进 —— 世界整体停摆（结算面板的飞入动画由 update 推进）。

void PlayingState::updateKinematics(float deltaTime) {
    if (!m_world.player) return;        // 世界未装配（关卡表未命中）
    if (m_level.frozen()) return;
    if (!m_stepApply) return;           // F 单步冻结：本帧未放行 → 位姿不推进
    if (m_stepMode) deltaTime = kStepDt_s;   // ★ 必须与 update 的固定步长一致

    m_world.player->updateKinematics(deltaTime);      // 船（含装甲世界位姿同步）
    for (auto& enemy : m_world.enemies) enemy.updateKinematics(deltaTime);
    for (auto& b : m_world.bullets)   b.updateKinematics(deltaTime);
    for (auto& f : m_world.fragments) f.updateKinematics(deltaTime);
    for (auto& m : m_world.missiles)  m.updateKinematics(deltaTime);
    m_particles.updateKinematics(deltaTime);
}

// ============================================================
// render — 转调渲染器
// ============================================================
// 全部绘制都在 world/PlayingRenderer 里（含层序契约与两个坐标系的分界）。
// 本状态只把【本帧的世界 + 相机 + 绘制要用的外部系统】递过去。

void PlayingState::render(sf::RenderWindow& window) {
    if (!m_world.player) return;   // 世界未装配（关卡表未命中）—— 不能把空指针递给渲染器
    RenderSystems fx{m_bloom, m_particles, m_simpleExhaust, m_impingement,
                     m_ui, m_endPanel, m_levelStepText, m_mouseWorld, m_snap};
    m_renderer.draw(window, m_camera, m_world, m_level, fx, m_showUi, m_tabHeld);

    if (m_debugNav) {
        window.setView(m_camera.worldView());
        const float L   = 250.f;                       // 方向线长度（世界单位）
        const float d2r = Const::PI / 180.f;
        std::vector<sf::Vertex> verts;
        verts.reserve(m_world.enemies.size() * 6);
        for (auto& e : m_world.enemies) {
            if (e.isDead()) continue;
            const sf::Vector2f p = e.getPosition();
            const float a = e.getAngle() * d2r;
            const sf::Vector2f bow(std::cos(a), std::sin(a));
            auto addLine = [&verts](sf::Vector2f origin, sf::Vector2f dir, sf::Color c) {
                sf::Vertex v0; v0.position = origin;        v0.color = c;
                sf::Vertex v1; v1.position = origin + dir;  v1.color = c;
                verts.push_back(v0);
                verts.push_back(v1);
            };
            addLine(p, bow * L, sf::Color::Yellow);                    // 舰艏指向
            addLine(p, e.shipAiState.dbgAimDir * L, sf::Color::Red);   // 对敌瞄准
            addLine(p, e.shipAiState.dbgThrustDir * L, sf::Color::Cyan); // 推力/目标速度
        }
        if (!verts.empty())
            window.draw(verts.data(), verts.size(), sf::PrimitiveType::Lines);
    }
}
