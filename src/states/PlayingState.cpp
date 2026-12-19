#include "PlayingState.h"
#include "core/audio/music.h"
#include "Utility.h"
#include "GameSettings.h"
#include "TimeScale.h"
#include "Constants.h"
#include "../world/effects.h"
#include "../world/EntityCleanup.h"
#include "../world/FireControl.h"
#include "core/ScreenFlash.h"
#include "../world/NuclearExplosion.h"
#include "../world/HitCamera.h"
#include "../fleet/EnemyFleetCommander.h"
#include "../system/armor/ArmorSystem.h"
#include "../core/Palette.h"   // 配色真源
#include "../ui/UiTheme.h"     // 结算面板的逻辑画布坐标
#include "../shipyard/ShipConfigIO.h"
#include "../shipyard/MissileRegistry.h"
#include "../shipyard/ModuleRegistry.h"
#include "../shipyard/ShipHardware.h"
#include "../levels/LevelDef.h"
#include <cmath>
#include <algorithm>
#include <array>
#include <chrono>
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

// ── 中键性能测试：在鼠标位置虚空生成一批反舰导弹（同屏大量导弹的负载注入）──
// ★ 不走发射器、不扣弹药、不属于任何批次（batchId = -1）。
//   初速方向 360° 均匀分布：避免 100 枚叠在同一点、同一方向起飞。
constexpr int         kTestSwarmCount      = 100;      // 每次点击生成的枚数
constexpr float       kTestSwarmSpeed_mps  = 20.f;     // 初速绝对值 (m/s)
constexpr const char* kTestSwarmMissileId  = "KE_IV";  // 动能弹种（data/missiles）

// ── 调试统计行（帧率下方）的刷新周期 ──
constexpr float kStatsInterval_s = 0.1f;
// 分段耗时的平滑系数（指数滑动平均）：τ ≈ 1/(10Hz × 0.3) ≈ 0.33 s，切开关后 1 秒内收敛
constexpr float kStatsEmaAlpha = 0.3f;

// 分段计时：steady_clock 时间差 → 毫秒
float msBetween(std::chrono::steady_clock::time_point a,
                std::chrono::steady_clock::time_point b) {
    return std::chrono::duration<float, std::milli>(b - a).count();
}

// ── F 单步（调试）的固定步长 ──
// ★ update 与 updateKinematics 必须同值，否则位姿推进步长与物理步长不一致。
constexpr float kStepDt_s = 1.f / 960.f;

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
    leaveRemoteScope();
    destroyWorld();
}

void PlayingState::leaveRemoteScope() {
    if (!m_remoteScopeActive) return;
    m_remoteScopeActive = false;
    if (m_window && m_window->hasFocus()) {
        const int maxX = std::max(0, static_cast<int>(m_window->getSize().x) - 1);
        const int maxY = std::max(0, static_cast<int>(m_window->getSize().y) - 1);
        sf::Mouse::setPosition(
            {std::clamp(static_cast<int>(std::lround(m_remoteScopeVirtualPx.x)), 0, maxX),
             std::clamp(static_cast<int>(std::lround(m_remoteScopeVirtualPx.y)), 0, maxY)},
            *m_window);
    }
}

void PlayingState::cycleMainGunSlot(int direction) {
    if (!m_world.player || m_world.player->isDead()) return;
    ShipHardware& hardware = m_world.player->hardware();
    const Gun* primary = hardware.primaryGun();
    if (!primary) return;
    const int count = primary->getSlotCount();
    if (count <= 1) return;

    int next = (primary->currentSlot() + direction) % count;
    if (next < 0) next += count;
    for (Gun& gun : hardware.guns) {
        if (next < gun.getSlotCount()) gun.selectSlot(next);
    }
}


void PlayingState::initWorld() {
    destroyWorld();
    MissileRegistry::reload();
    ModuleRegistry::reload();

    FireControl::resetGlobalBatches();

    const Levels::LevelDef* level = Levels::findLevel(m_levelId);
    if (!level) {
        std::cerr << "[Level] unknown level id: " << m_levelId << "\n";
        return;
    }

    // 本局生命周期（锁存 / 用时 / 余韵 / 定格 / 结算数据）绑定本关并清零。
    // level 指向进程级 static 表，存活期覆盖本状态，可安全持有裸指针。
    m_level.begin(*level);

    // 诊断开关复位：F2 的隐藏状态不跨局继承（否则新一局看着像 UI 坏了）
    m_showUi = true;
    m_peakBullets = 0;
    m_peakFragments = 0;
    m_peakFragRounds = 0;
    m_peakFragHits = 0;
    m_peakFragSpawned = 0;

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
    m_hitFlashes.clear();
    NuclearExplosionSystem::getInstance().clear();
    HitCameraSystem::getInstance().clear();

    m_enemyFleets.clear();   // 舰队编组随世界重建清空（决策者保留）

    SoundEffectPlayer::getInstance().stopAllEffect();
}


void PlayingState::rebuildUiView() {
    if (!m_window) return;

    m_camera.onWindowResized(m_window->getSize());
    m_simpleExhaust.resetRT();
}


void PlayingState::handleEvent(const sf::Event& event, sf::RenderWindow& window) {
    // ★ 窗口拉伸必须【最先处理、且不受定格早退影响】：结算定格期间 update() 会早退，
    //   相机两个 view 的尺寸若不在这里刷新就会停在旧尺寸 → 面板与 HUD 被拉伸。
    if (event.is<sf::Event::Resized>()) {
        rebuildUiView();
        m_ui.layoutForWindow(window);
        m_endPanel.layoutForWindow(window);
    }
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

    if (m_remoteScopeActive) {
        const auto* right = event.getIf<sf::Event::MouseButtonPressed>();
        if (right && right->button == sf::Mouse::Button::Right) {
            if (m_world.player && !m_world.player->isDead()) {
                const sf::View& mainView = m_camera.worldView();
                const sf::Vector2f center = m_mouseWorld;   // 与上一帧遥感画面的中心一致
                const sf::Vector2f half =
                    PlayingRenderer::remoteScopeWorldSize(mainView.getSize(), m_camera.zoom()) * 0.5f;
                Body* nearest = nullptr;
                float bestD2 = std::numeric_limits<float>::max();
                for (ShipEnemy& enemy : m_world.enemies) {
                    if (enemy.isWreck() || enemy.isDead()) continue;
                    const sf::Vector2f d = enemy.getPosition() - center;
                    if (std::abs(d.x) > half.x || std::abs(d.y) > half.y) continue;
                    const float d2 = d.x * d.x + d.y * d.y;
                    if (d2 < bestD2) {
                        bestD2 = d2;
                        nearest = &enemy;
                    }
                }
                if (nearest) m_world.player->fireControl().lockShip(nearest);
            }
            return;   // Tab 遥感期间右键只做“锁定画面中心最近敌舰”
        }
    }

    // Alt 自瞄：只在按下沿切换，忽略按住产生的重复 KeyPressed；松开后才允许下一次切换。
    if (const auto* key = event.getIf<sf::Event::KeyReleased>()) {
        if (key->code == sf::Keyboard::Key::LAlt ||
            key->code == sf::Keyboard::Key::RAlt) {
            m_altHeld = false;
        }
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
            // 整块 UI 开关：关掉时只留帧率（对比 UI 绘制开销用）
            m_showUi = !m_showUi;
            std::cout << "[UI] " << (m_showUi ? "ON" : "OFF (fps only)") << "\n";
        }
        if (key->code == sf::Keyboard::Key::F3) {
            m_ui.toggleStats();
            std::cout << "[Perf] debug stats " << (m_ui.statsVisible() ? "ON" : "OFF") << "\n";
        }
        if (key->code == sf::Keyboard::Key::F4) {
            m_debugNav = !m_debugNav;
            std::cout << "[Nav] debug print " << (m_debugNav ? "ON" : "OFF") << "\n";
        }
        if ((key->code == sf::Keyboard::Key::LAlt ||
             key->code == sf::Keyboard::Key::RAlt) && !m_altHeld) {
            m_altHeld = true;
            m_autoAim = !m_autoAim;
        }
        if (key->scancode == sf::Keyboard::Scancode::CapsLock) m_camera.toggleLookAhead();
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
            leaveRemoteScope();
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
        if (mw->wheel == sf::Mouse::Wheel::Vertical && mw->delta != 0.f) {
            if (m_remoteScopeActive) {
                // 滚轮上 = 上一槽、滚轮下 = 下一槽（与列表滚动方向一致），循环。
                cycleMainGunSlot((mw->delta > 0.f) ? -1 : 1);
            } else {
                m_camera.zoomBy((mw->delta > 0.f) ? 0.9f : 1.1f);   // 限幅在 Camera 内
            }
        }
    }

    if (const auto* mr = event.getIf<sf::Event::MouseButtonReleased>()) {
        if (mr->button == sf::Mouse::Button::Left) m_uiMouseCaptured = false;
    }

    bool uiRightPress = false;
    {
        sf::View prevView = window.getView();
        window.setView(m_camera.uiView());
        const bool uiUsed = m_ui.handleEvent(event, window);
        window.setView(prevView);

        if (uiUsed) {
            if (const auto* mb = event.getIf<sf::Event::MouseButtonPressed>())
                if (mb->button == sf::Mouse::Button::Left) m_uiMouseCaptured = true;
            if (const auto* mb = event.getIf<sf::Event::MouseButtonPressed>())
                if (mb->button == sf::Mouse::Button::Right) uiRightPress = true;
        }
    }

    if (!m_uiMouseCaptured) {
        if (const auto* mb = event.getIf<sf::Event::MouseButtonPressed>()) {
            // 右键选中敌舰：小地图方框内只查小地图标记，否则退回主视图命中（命中即锁定/解锁）
            if (mb->button == sf::Mouse::Button::Right && !uiRightPress &&
                m_world.player && !m_world.player->isDead()) {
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
            // 中键：性能测试 —— 在鼠标位置虚空生成一批导弹。此处就把生成点换算成世界坐标，
            //   真正的生成在 update 的物理阶段之前（好让它们在同一 tick 就参与物理）。
            if (mb->button == sf::Mouse::Button::Middle && m_world.player
                && !m_world.player->isDead() && m_window) {
                m_spawnSwarm    = true;
                m_spawnSwarmPos = m_window->mapPixelToCoords(mb->position, m_camera.worldView());
            }
            if (mb->button == sf::Mouse::Button::Left) {
                const sf::Vector2i px(mb->position.x, mb->position.y);
                if (!m_remoteScopeActive && m_renderer.minimapClick(px)) {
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
    const bool wantRemoteScope = !m_level.frozen() && m_window->hasFocus()
        && sf::Keyboard::isKeyPressed(sf::Keyboard::Key::Tab);
    if (m_remoteScopeActive && !wantRemoteScope) leaveRemoteScope();

    const float frameDt = deltaTime;

    m_stepApply   = !m_stepMode || m_stepPending;
    m_stepPending = false;
    if (!m_stepApply) return;
    if (m_stepMode) deltaTime = kStepDt_s;

    const auto tFrameStart = std::chrono::steady_clock::now();
    FireControl::beginFrame();   // 帧号 +1：火控的"id → 存活弹"索引按帧惰性重建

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
    m_hitFlashes.update(deltaTime);
    NuclearExplosionSystem::getInstance().setObserver(m_world.player->getPosition(),
                                                      m_world.player->getVelocity());
    NuclearExplosionSystem::getInstance().update(deltaTime);
    HitCameraSystem::getInstance().update(deltaTime, m_world);

    const int maxVirtualX = std::max(0, static_cast<int>(m_window->getSize().x) - 1);
    const int maxVirtualY = std::max(0, static_cast<int>(m_window->getSize().y) - 1);
    bool enteringRemoteScope = false;
    if (wantRemoteScope && !m_remoteScopeActive) {
        const sf::Vector2i mousePx = sf::Mouse::getPosition(*m_window);
        m_remoteScopeVirtualPx = {
            std::clamp(static_cast<float>(mousePx.x), 0.f, static_cast<float>(maxVirtualX)),
            std::clamp(static_cast<float>(mousePx.y), 0.f, static_cast<float>(maxVirtualY))};
        m_remoteScopeActive = true;
        enteringRemoteScope = true;
    }
    const sf::Vector2i remoteCenterPx(m_window->getSize().x / 2,
                                      m_window->getSize().y / 2);
    if (m_remoteScopeActive && !enteringRemoteScope) {
        // 相对位移累积到独立虚拟像素；它限幅在主窗口内，不跟着物理鼠标回中。
        const sf::Vector2i nowPx = sf::Mouse::getPosition(*m_window);
        const sf::Vector2f deltaPx(static_cast<float>(nowPx.x - remoteCenterPx.x),
                                   static_cast<float>(nowPx.y - remoteCenterPx.y));
        m_remoteScopeVirtualPx += deltaPx * PlayingRenderer::remoteScopeMouseGain(m_camera.zoom());
        m_remoteScopeVirtualPx.x = std::clamp(m_remoteScopeVirtualPx.x, 0.f,
                                               static_cast<float>(maxVirtualX));
        m_remoteScopeVirtualPx.y = std::clamp(m_remoteScopeVirtualPx.y, 0.f,
                                               static_cast<float>(maxVirtualY));
    }
    if (m_remoteScopeActive) sf::Mouse::setPosition(remoteCenterPx, *m_window);

    // 1. 采集输入（鼠标像素用于相机 look-ahead 与瞄准）
    InputSnapshot input = InputSnapshot::capture(deltaTime, *m_window);
    input.mouseLeft = input.mouseLeft && !m_uiMouseCaptured;

    // 相机跟随。★ look-ahead 阻尼偏移每 tick 只在这里推进一次（本 tick 唯一一次）；
    //   此后只是 setView 使用它 —— 位姿推进在 render 之后，故不再需要“绘制前再对准”。
    // ★ 遥感期间把等效虚拟鼠标像素（限幅到主窗内）喂给主镜头 look-ahead，
    //   镜头因此跟着实际遥感瞄准方向偏移；物理鼠标本身始终在回中原点。
    sf::Vector2i cameraMousePx = input.mousePixel;
    if (m_remoteScopeActive) {
        cameraMousePx.x = std::clamp(static_cast<int>(std::lround(m_remoteScopeVirtualPx.x)),
                                     0, maxVirtualX);
        cameraMousePx.y = std::clamp(static_cast<int>(std::lround(m_remoteScopeVirtualPx.y)),
                                     0, maxVirtualY);
    }
    m_camera.update(m_world.player->getPosition(), deltaTime,
                    m_window->getSize(), cameraMousePx);
    m_window->setView(m_camera.worldView());

    std::vector<UICommand> uiCmds = m_ui.getCommandQueue().drain();

    // 鼠标世界坐标：本 tick 只换算一次，供 setNukeAim / gun.aimPos / 预瞄框 / 准星共用
    //   —— 相机与本帧渲染读的是同一状态，不需要（也不允许）第二次换算。
    if (m_remoteScopeActive) {
        const sf::Vector2i aimPx(static_cast<int>(std::lround(m_remoteScopeVirtualPx.x)),
                                 static_cast<int>(std::lround(m_remoteScopeVirtualPx.y)));
        m_mouseWorld = m_window->mapPixelToCoords(aimPx, m_camera.worldView());
    } else {
        m_mouseWorld = m_window->mapPixelToCoords(input.mousePixel, m_camera.worldView());
    }

    // 2. PlayerCmd 生成 ShipCommand
    ShipCommand playerCmd = m_playerCmd.build(input, uiCmds);

    m_world.player->fireControl().setNukeAim(m_mouseWorld);

    // 主炮辅助瞄准：每帧在光标屏幕半径内重新选目标；没目标只回退鼠标直射，
    // autoAIM 开关保持（不因丢目标自动关闭）。
    Body* autoTarget = nullptr;
    if (m_autoAim && !m_remoteScopeActive) {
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
    if (m_autoAim && !m_remoteScopeActive && autoTarget) {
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

    // ── 中键性能测试：虚空生成一批动能反舰导弹 ──
    //   放在玩家开火之后、物理阶段之前 ⇒ 本 tick 就参与碰撞/制导/渲染。
    if (m_spawnSwarm) {
        m_spawnSwarm = false;
        spawnTestMissileSwarm(m_spawnSwarmPos);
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

    const auto tCmdDone = std::chrono::steady_clock::now();   // 指令/火控段结束

    // 物理阶段（弹道 → 碰撞 → 制导 → 核弹 → 尾焰）。段内顺序即契约，见 world/PhysicsStep.h
    m_physics.step(m_world, m_particles, m_hitFlashes, m_simpleExhaust, m_impingement,
                   deltaTime, m_playerInvincible);

    const auto tPhysDone = std::chrono::steady_clock::now();  // 物理段结束
    m_peakBullets   = std::max(m_peakBullets,   static_cast<int>(m_world.bullets.size()));
    m_peakFragments = std::max(m_peakFragments, static_cast<int>(m_world.fragments.size()));
    {
        const solidImpact::FrameProfile& fp = solidImpact::lastFrameProfile();
        m_peakFragRounds  = std::max(m_peakFragRounds,  fp.fragRounds);
        m_peakFragHits    = std::max(m_peakFragHits,    fp.fragHits);
        m_peakFragSpawned = std::max(m_peakFragSpawned, fp.fragSpawned);
    }

    // 物理阶段末回收（渲染前）。★ 位置是契约：物理之后、关卡判定与遥测之前 ——
    //   判定读到的存活数必须是本帧最终值；放在 render 之前，死物就不会多画一帧。
    //   见 world/EntityCleanup.h
    entityCleanup::run(m_world);

    const auto tCleanDone = std::chrono::steady_clock::now(); // 回收段结束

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

    // 调试统计行：子弹/破片数 + 分段耗时（刷新周期内取峰值）—— 逐帧改文本会每帧重排字形。
    m_statsTimer += frameDt;
    if (m_statsTimer >= kStatsInterval_s) {
        m_statsTimer = 0.f;
        const int bullets   = static_cast<int>(m_world.bullets.size());
        const int fragments = static_cast<int>(m_world.fragments.size());
        // 分段耗时（EMA 平滑）：CMD = 指令/火控，PHYS = 物理，CLEAN = 回收，
        //                      KIN = 帧末运动学推进，REND = 渲染
        m_msCmd    += (msBetween(tFrameStart, tCmdDone)  - m_msCmd)    * kStatsEmaAlpha;
        m_msPhys   += (msBetween(tCmdDone, tPhysDone)    - m_msPhys)   * kStatsEmaAlpha;
        m_msClean  += (msBetween(tPhysDone, tCleanDone)  - m_msClean)  * kStatsEmaAlpha;
        m_msKin    += (m_msKinRaw                        - m_msKin)    * kStatsEmaAlpha;
        m_msRender += (m_msRenderRaw                     - m_msRender) * kStatsEmaAlpha;

        // PHYS 内部：solidImpact 三段；RST = 物理阶段内其余部分
        const solidImpact::FrameProfile& prof = solidImpact::lastFrameProfile();
        m_solidMs[0] += (prof.missileMs  - m_solidMs[0]) * kStatsEmaAlpha;
        m_solidMs[1] += (prof.bulletMs   - m_solidMs[1]) * kStatsEmaAlpha;
        m_solidMs[2] += (prof.fragmentMs - m_solidMs[2]) * kStatsEmaAlpha;
        m_solidMs[3] += (prof.fragCollisionMs - m_solidMs[3]) * kStatsEmaAlpha;
        m_solidMs[4] += (prof.fragSpawnMs     - m_solidMs[4]) * kStatsEmaAlpha;
        m_solidMs[5] += (prof.fragCalcMs      - m_solidMs[5]) * kStatsEmaAlpha;
        m_solidMs[6] += (prof.fragApplyMs     - m_solidMs[6]) * kStatsEmaAlpha;
        const float fragScanMs = std::max(0.f, m_solidMs[3] - m_solidMs[5] - m_solidMs[6]);
        const float physRest = std::max(0.f, m_msPhys
            - (m_solidMs[0] + m_solidMs[1] + m_solidMs[2]));

        // 覆盖层分段（UI / 地图 / 读数 / 关卡字 / 损伤图 / 准星）
        const float* uiMs = m_renderer.overlayMs();
        for (int i = 0; i < PlayingRenderer::kOverlayParts; ++i)
            m_uiMs[i] += (uiMs[i] - m_uiMs[i]) * kStatsEmaAlpha;

        // 世界层分段（子弹泛光 / 命中闪光）
        const float* wMs = m_renderer.worldMs();
        for (int i = 0; i < PlayingRenderer::kWorldParts; ++i)
            m_worldMs[i] += (wMs[i] - m_worldMs[i]) * kStatsEmaAlpha;

        char buf[512];
        snprintf(buf, sizeof(buf),
                 "BULLETS %d  FRAGS %d  PEAK %d/%d | "
                 "CMD %.2f  PHYS %.2f  CLEAN %.2f  KIN %.2f  REND %.2f ms | "
                 "PHYS [MIS %.2f  BUL %.2f  FRG %.2f  RST %.2f] | "
                 "FRG [SCAN %.2f CALC %.2f APPLY %.2f GEN %.2f] RND %d HIT %d SPWN %d",
                 bullets, fragments, m_peakBullets, m_peakFragments,
                 static_cast<double>(m_msCmd), static_cast<double>(m_msPhys),
                 static_cast<double>(m_msClean), static_cast<double>(m_msKin),
                 static_cast<double>(m_msRender),
                 static_cast<double>(m_solidMs[0]), static_cast<double>(m_solidMs[1]),
                 static_cast<double>(m_solidMs[2]), static_cast<double>(physRest),
                 static_cast<double>(fragScanMs), static_cast<double>(m_solidMs[5]),
                 static_cast<double>(m_solidMs[6]), static_cast<double>(m_solidMs[4]),
                 m_peakFragRounds, m_peakFragHits, m_peakFragSpawned);
        m_ui.setStats(buf);
        m_peakBullets   = bullets;
        m_peakFragments = fragments;
        m_peakFragRounds = 0;
        m_peakFragHits = 0;
        m_peakFragSpawned = 0;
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
// spawnTestMissileSwarm — 中键性能测试：在鼠标位置虚空生成一批导弹
// ============================================================
// ★ 不走发射器/弹架：不扣弹药、不占坑位、batchId = -1（不进火控批次统计与核爆连锁）。
//   归属 = 玩家(0)：敌舰火控会按真实逻辑把它们当威胁处理（这正是要测的负载）。
//   无锁定目标则不生成 —— 没有制导的弹会直线飞走，负载一秒就散了。

void PlayingState::spawnTestMissileSwarm(sf::Vector2f center) {
    Body* target = m_world.player->fireControl().lockedShip();
    if (!target || target->isDead()) return;

    const MissileAmmoType* ammo = MissileRegistry::get(kTestSwarmMissileId);
    if (!ammo) {
        std::cerr << "[Test] missile type unavailable: " << kTestSwarmMissileId << "\n";
        return;
    }

    LaunchCommand cmd;
    cmd.target  = target;
    cmd.mission = Mission::AntiShip;
    cmd.batchId = -1;

    for (int i = 0; i < kTestSwarmCount; ++i) {
        const float rad = 2.f * Const::PI * static_cast<float>(i)
                        / static_cast<float>(kTestSwarmCount);
        const sf::Vector2f dir(std::cos(rad), std::sin(rad));
        m_world.missiles.emplace_back(center, dir * kTestSwarmSpeed_mps,
                                      0, target, *ammo, cmd);
    }
}

// ============================================================
// updateKinematics — 本 tick 末尾的运动学推进（位姿唯一写点）
// ============================================================
// ★ 本函数晚于 render 被调用，所以本帧的物理与本帧画面读到的永远是同一份状态。
// ★ 定格时不推进 —— 世界整体停摆（结算面板的飞入动画由 update 推进）。

void PlayingState::updateKinematics(float deltaTime) {
    if (!m_world.player) return;        // 世界未装配（关卡表未命中）
    if (m_level.frozen()) return;
    if (!m_stepApply) return;           // F 单步冻结：本帧未放行 → 位姿不推进
    if (m_stepMode) deltaTime = kStepDt_s;   // ★ 必须与 update 的固定步长一致

    const auto tKinStart = std::chrono::steady_clock::now();
    m_world.player->updateKinematics(deltaTime);      // 船（含装甲世界位姿同步）
    for (auto& enemy : m_world.enemies) enemy.updateKinematics(deltaTime);
    for (auto& b : m_world.bullets)   b.updateKinematics(deltaTime);
    for (auto& f : m_world.fragments) f.updateKinematics(deltaTime);
    for (auto& m : m_world.missiles)  m.updateKinematics(deltaTime);
    m_particles.updateKinematics(deltaTime);
    m_msKinRaw = msBetween(tKinStart, std::chrono::steady_clock::now());
}

// ============================================================
// render — 转调渲染器
// ============================================================

void PlayingState::render(sf::RenderWindow& window) {
    if (!m_world.player) return;   // 世界未装配（关卡表未命中）—— 不能把空指针递给渲染器
    RenderSystems fx{m_bloom, m_particles, m_simpleExhaust, m_impingement,
                     m_ui, m_endPanel, m_levelStepText, m_mouseWorld, m_snap,
                     m_hitFlashes, m_remoteScopeActive, m_remoteScopeVirtualPx};
    const auto tRenderStart = std::chrono::steady_clock::now();
    m_renderer.draw(window, m_camera, m_world, m_level, fx, m_showUi);
    m_msRenderRaw = msBetween(tRenderStart, std::chrono::steady_clock::now());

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
