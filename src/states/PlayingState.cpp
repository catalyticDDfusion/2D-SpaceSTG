#include "PlayingState.h"
#include "PausedState.h"
#include "MainMenuState.h"
#include "SettingsState.h"
#include "StateMachine.h"
#include "WorldContext.h"
#include "../world/music.h"
#include "Utility.h"
#include "../world/effects.h"
#include "../world/aimBox.h"
#include "../world/ArmorCollision.h"
#include "../world/AreaDamage.h"
#include "../system/armor/ArmorSystem.h"
#include "../system/weapon/warhead/Warhead.h"
#include "../shipyard/PrefabShips.h"
#include <cmath>
#include <algorithm>
#include <iostream>

// ============================================================
// 构造
// ============================================================

PlayingState::PlayingState() = default;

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

void PlayingState::initWorld() {
    destroyWorld();

    auto playerCfg = PrefabShips::PlayerStandard();
    m_playerShip = std::make_unique<ShipPlayer>(
        playerCfg,
        sf::Vector2f(800.f, 400.f), sf::Vector2f(0.f, 0.f));

    m_playerShip->setBloom(&m_bloom);
    m_playerShip->setParticles(&m_particles);

    // 绑定 PlayerCmd 能力
    m_playerCmd.bindCapabilities(m_playerShip->getCapabilities());

    // 设置敌人模板
    auto enemyCfg = PrefabShips::EnemyStandard();
    m_enemyCmd.bindCapabilities(enemyCfg.toCapabilities());

    m_enemies.clear();
    // 测试用：生成 2 条敌舰
    m_enemies.emplace_back(enemyCfg, sf::Vector2f(10000.f, 0.f),    sf::Vector2f(0.f, 0.f));
    m_enemies.emplace_back(enemyCfg, sf::Vector2f(10000.f, 1000.f), sf::Vector2f(0.f, 0.f));
    m_bullets.clear();
    m_missiles.clear();
    m_explosions.clear();

    m_bulletId = 0;
    m_currentZoom = 1.0f;
    m_gameView.setCenter(m_playerShip->getPosition());
    m_gameView.setSize(sf::Vector2f(1600.f, 1200.f));

    // 初始化 letterbox viewport（否则要等第一次 resize 事件才正确）
    applyLetterbox();
}

void PlayingState::destroyWorld() {
    if (m_playerShip) {
        if (m_playerShip->m_thrustHandle >= 0) {
            SoundEffectPlayer::getInstance().stopLooped(m_playerShip->m_thrustHandle);
        }
        m_playerShip.reset();
    }
    m_enemies.clear();
    m_bullets.clear();
    m_missiles.clear();
    m_explosions.clear();
    m_bulletId = 0;

    SoundEffectPlayer::getInstance().stopAllEffect();
}

// ============================================================
// applyLetterbox — 根据窗口实际尺寸计算并应用 letterbox viewport
// ============================================================

void PlayingState::applyLetterbox() {
    if (!m_window) return;

    auto size = m_window->getSize();
    float targetRatio = 1600.f / 1200.f;
    float windowRatio = static_cast<float>(size.x) / static_cast<float>(size.y);

    float sizeX = 1.f, sizeY = 1.f;
    float posX  = 0.f, posY  = 0.f;

    if (windowRatio > targetRatio) {
        sizeX = targetRatio / windowRatio;
        posX  = (1.f - sizeX) / 2.f;
    } else {
        sizeY = windowRatio / targetRatio;
        posY  = (1.f - sizeY) / 2.f;
    }
    m_letterboxViewport = sf::FloatRect({posX, posY}, {sizeX, sizeY});

    m_gameView = m_window->getDefaultView();
    m_gameView.setViewport(m_letterboxViewport);

    m_uiView = m_window->getDefaultView();
    m_uiView.setViewport(m_letterboxViewport);
}

// ============================================================
// 事件处理
// ============================================================

void PlayingState::handleEvent(const sf::Event& event, sf::RenderWindow& window) {
    // Esc → 暂停
    if (event.is<sf::Event::KeyPressed>()) {
        const auto& key = event.getIf<sf::Event::KeyPressed>();
        if (key->code == sf::Keyboard::Key::Escape && m_fsm) {
            auto paused = std::make_unique<PausedState>();
            paused->setOnResume([this]() {
                m_fsm->pop();
            });
            paused->setOnReturnToMenu([this]() {
                m_fsm->pop();
                m_fsm->pop();
                auto menu = std::make_unique<MainMenuState>();
                menu->setWindow(m_window);
                menu->setOnStartGame([this]() {
                    auto playing = std::make_unique<PlayingState>();
                    playing->setWindow(m_window);
                    m_fsm->replace(std::move(playing));
                });
                menu->setOnSettings([this]() {
                    auto settings = std::make_unique<SettingsState>();
                    settings->layoutForWindow(*m_window);
                    settings->setOnBack([this]() { m_fsm->pop(); });
                    m_fsm->push(std::move(settings));
                });
                menu->setOnExitGame([this]() {
                    if (m_window) m_window->close();
                });
                m_fsm->replace(std::move(menu));
            });
            paused->layoutForWindow(window);

            MusicPlayer::getInstance().pause();
            if (m_playerShip && m_playerShip->m_thrustHandle >= 0) {
                SoundEffectPlayer::getInstance().stopLooped(m_playerShip->m_thrustHandle);
                m_playerShip->m_thrustHandle = -1;
            }

            m_fsm->push(std::move(paused));
            return;
        }
    }

    // 窗口拉伸
    if (const auto* resized = event.getIf<sf::Event::Resized>()) {
        applyLetterbox();
    }

    // 滚轮缩放
    if (const auto* mw = event.getIf<sf::Event::MouseWheelScrolled>()) {
        if (mw->wheel == sf::Mouse::Wheel::Vertical) {
            m_currentZoom *= (mw->delta > 0) ? 0.9f : 1.1f;
            if (m_currentZoom < 0.2f) m_currentZoom = 0.2f;
            if (m_currentZoom > 20.0f) m_currentZoom = 20.0f;
        }
    }

    // ★ 鼠标左键点击 → 锁定/解锁敌舰
    if (const auto* mb = event.getIf<sf::Event::MouseButtonPressed>()) {
        if (mb->button == sf::Mouse::Button::Left && m_playerShip && !m_playerShip->isDead()) {
            sf::Vector2f clickWorld = window.mapPixelToCoords(
                sf::Vector2i(mb->position.x, mb->position.y), m_gameView);

            // 检测点击是否落在某艘敌舰上
            ShipEnemy* clicked = nullptr;
            for (auto& enemy : m_enemies) {
                if (enemy.isDead()) continue;
                sf::FloatRect bounds = enemy.getBounds();
                if (bounds.contains(clickWorld)) {
                    clicked = &enemy;
                    break;
                }
            }

            if (clicked) {
                m_playerShip->fireControl().lockShip(clicked);
                m_lockIndicator.setTarget(clicked->getPosition());
            }
        }
    }

    // 测试: 右键生成敌方导弹
    if (const auto* mb = event.getIf<sf::Event::MouseButtonPressed>()) {
        if (mb->button == sf::Mouse::Button::Right && m_playerShip && !m_playerShip->isDead()) {
            sf::Vector2i pixel(mb->position.x, mb->position.y);
            sf::Vector2f worldPos = window.mapPixelToCoords(pixel, m_gameView);

            sf::Vector2f toPlayer = m_playerShip->getPosition() - worldPos;
            float dist = std::sqrt(toPlayer.x * toPlayer.x + toPlayer.y * toPlayer.y);
            if (dist > 0.0001f) toPlayer /= dist;
            sf::Vector2f initVel = toPlayer * 50.f;

            LaunchCommand testCmd{m_playerShip.get(), GuidanceMode::ImprovedPN,
                                   5.f, FuzeMode::Contact, 200.f, 10.f};
            m_missiles.emplace_back(worldPos, initVel, 1,
                                     m_playerShip.get(), PrefabShips::HVAR, testCmd);
            auto& missile = m_missiles.back();
            missile.setParticles(&m_particles);
            missile.setExhaustRenderer(&m_simpleExhaust);
        }
    }

    // 转发给 UI（切到 UI view 确保按钮坐标映射正确）
    {
        sf::View prevView = window.getView();
        window.setView(m_uiView);
        m_ui.handleEvent(event, window);
        window.setView(prevView);
    }
}

// ============================================================
// 更新
// ============================================================

void PlayingState::update(float deltaTime) {
    if (!m_playerShip) return;

    // 视图跟随
    m_gameView.setCenter(m_playerShip->getPosition());
    m_gameView.setSize(sf::Vector2f(1600.f, 1200.f) * m_currentZoom);
    if (m_window) m_window->setView(m_gameView);

    // ── ★ 新流程: 输入 → Cmd → 执行 → 物理 ──

    // 1. 采集输入
    InputSnapshot input = InputSnapshot::capture(deltaTime, *m_window);
    std::vector<UICommand> uiCmds = m_ui.getCommandQueue().drain();

    // ★ 预计算鼠标世界/UI坐标（每帧一次，后续消费者复用）
    m_mouseWorld = m_window->mapPixelToCoords(input.mousePixel, m_gameView);
    m_mouseUI    = m_window->mapPixelToCoords(input.mousePixel, m_uiView);

    // 2. PlayerCmd 生成 ShipCommand
    ShipCommand playerCmd = m_playerCmd.build(input, uiCmds);

    // ★ FireControl：同步鼠标指向（核拦截弹瞄准方向）
    m_playerShip->fireControl().setNukeAim(m_mouseWorld);

    // ★ LockIndicator 更新（同步锁定目标位置，清除死亡目标）
    {
        Body* locked = m_playerShip->fireControl().lockedShip();
        if (locked && !locked->isDead()) {
            m_lockIndicator.setTarget(locked->getPosition());
        } else if (locked && locked->isDead()) {
            m_playerShip->fireControl().unlockShip();
            m_lockIndicator.clearTarget();
        }
        m_lockIndicator.update(deltaTime);
    }

    // 枪瞄准点：复用预计算的世界坐标
    playerCmd.fireGun.aimPoint = m_mouseWorld;

    // 3. ShipPlayer 执行命令
    auto results = m_playerShip->executeCommand(
        playerCmd, deltaTime, m_bullets, m_missiles, m_enemies, m_bulletId);

    // 4. 敌人: EnemyCmd → ShipCommand → executeCommand
    for (auto& enemy : m_enemies) {
        if (enemy.isDead()) continue;

        enemy.setParticles(&m_particles);
        enemy.setExhaustRenderer(&m_simpleExhaust);

        m_enemyCmd.bindCapabilities(enemy.getCapabilities());

        TelemetrySnapshot selfSnap = enemy.snapshot();
        ShipCommand enemyCmd = m_enemyCmd.build(
            selfSnap,
            m_playerShip->getPosition(),
            m_playerShip->getVelocity(),
            enemy.enemyGun.getBulletSpeed(),
            deltaTime,
            enemy.enemyNavParams);

        // 枪瞄准点: 世界空间 (从 EnemyCmd 的 aimPoint 拿到)
        // EnemyCmd 产出 aimPoint 已经在世界坐标

        enemy.executeCommand(enemyCmd, deltaTime,
                              m_bullets, m_missiles, m_bulletId,
                              m_playerShip.get());
    }

    // 5. 物理更新
    m_playerShip->updatePhysics(deltaTime);
    for (auto& enemy : m_enemies) {
        if (!enemy.isDead()) enemy.updatePhysics(deltaTime);
    }

    // ★ 引擎限幅回读：将衰减后的 k 同步回 PlayerCmd
    m_playerCmd.syncAfterburner(m_playerShip->m_cmdAfterburner);

    // ── 子弹/导弹/粒子 ──
    for (auto& bullet  : m_bullets)   bullet.update(deltaTime);
    for (auto& missile : m_missiles) {
        missile.setParticles(&m_particles);
        missile.update(deltaTime);
    }
    for (auto& exp     : m_explosions) exp.update(deltaTime);

    // 给导弹注入尾焰
    for (auto& missile : m_missiles) {
        missile.setExhaustRenderer(&m_simpleExhaust);
    }

    m_particles.update(deltaTime);
    SoundEffectPlayer::getInstance().update();

    // ── 自身位置指示器 ──
    m_myPosAimBox.update(m_playerShip->getPosition(), m_playerShip->getVelocity());

    // ── 碰撞 ──
    processCollisions();

    // ── 尾焰 ──
    {
        const auto& t = m_playerShip->m_propulsion.getTelemetry();
        float thrustForce = t.massFlowRate * t.exhaustVelocity;
        float jetPower    = 0.5f * thrustForce * t.exhaustVelocity;
        const auto& es    = m_playerShip->getExhaustState();

        m_playerShip->applyExhaustDamage(m_enemies, m_missiles, deltaTime);
        m_impingement.update(*m_playerShip, m_enemies, jetPower, thrustForce, es);
    }

    // ── 清理 ──
    cleanupDeadEntities();

    // ── UI ──
    TelemetrySnapshot snap = m_playerShip->snapshot();
    snap.lastFeedbacks = results;
    m_ui.update(snap);
}

// ============================================================
// processCollisions — 不变, 只更新类型名
// ============================================================

void PlayingState::processCollisions() {
    std::vector<ArmorSystem*> enemyArmors;
    for (auto& e : m_enemies)
        if (!e.isDead())
            enemyArmors.push_back(&e.armor);
    std::vector<ArmorSystem*> playerArmorList;
    if (!m_playerShip->isDead())
        playerArmorList.push_back(&m_playerShip->armor);

    // 导弹装甲也加入子弹碰撞目标列表
    for (auto& m : m_missiles) {
        if (m.isDead()) continue;
        if (m.ownerType != 0)
            enemyArmors.push_back(&m.getArmor());
        else
            playerArmorList.push_back(&m.getArmor());
    }

    // 导弹爆炸伤害目标列表（保留，核战斗部仍然扫全场）
    std::vector<ArmorSystem*> allTargets;
    allTargets.insert(allTargets.end(), enemyArmors.begin(), enemyArmors.end());
    allTargets.insert(allTargets.end(), playerArmorList.begin(), playerArmorList.end());

    // ★ 导弹只和 m_target 交互（AABB → 线段求交）──
    for (auto& m : m_missiles) {
        if (m.isDead()) continue;
        if (!m.m_target || m.m_target->isDead()) continue;

        ArmorSystem* tgtArmor = m.m_target->getArmorSystem();
        if (!tgtArmor) continue;

        bool hit = false;

        // ── 近炸 ──
        if (m.m_fuze == FuzeMode::Proximity) {
            sf::Vector2f tc = m.m_target->getPosition();
            sf::FloatRect tb = m.m_target->getBounds();
            float targetSize = std::max(tb.size.x, tb.size.y);
            float triggerR = targetSize + m.m_proxFuseDist;

            sf::Vector2f disp = m.getPosition() - m.getPrevPosition();
            if (disp.x == 0.f && disp.y == 0.f) disp = m.getVelocity() * 0.016f;
            sf::Vector2f nextPos = m.getPosition() + disp;
            float nd2 = (nextPos.x - tc.x) * (nextPos.x - tc.x)
                      + (nextPos.y - tc.y) * (nextPos.y - tc.y);
            if (nd2 < triggerR * triggerR) {
                auto expl = m.detonate(allTargets, m_missiles);
                SoundEffectPlayer::getInstance().play("nuke", 600.f, 1.f);
                m_explosions.push_back(expl);
                hit = true;
            }
        }

        if (hit) continue;

        // ── 碰炸：仅对目标装甲做 AABB 粗筛 → 线段求交 ──
        sf::Vector2f extrapEnd = m.getPosition() + m.getVelocity();
        float x0 = std::min(m.getPosition().x, extrapEnd.x) - 1.5f;
        float y0 = std::min(m.getPosition().y, extrapEnd.y) - 1.5f;
        float x1 = std::max(m.getPosition().x, extrapEnd.x) + 1.5f;
        float y1 = std::max(m.getPosition().y, extrapEnd.y) + 1.5f;
        sf::FloatRect missileAABB({x0, y0}, {x1 - x0, y1 - y0});

        auto opt = missileAABB.findIntersection(tgtArmor->GetAABB());
        if (!opt.has_value()) continue;

        sf::Vector2f lp  = tgtArmor->WorldToLocal(m.getPosition());
        sf::Vector2f lp2 = tgtArmor->WorldToLocal(m.getPosition() + m.getVelocity());
        sf::Vector2f lv  = lp2 - lp;

        struct Raw { float t; int idx; sf::Vector2f lp; };
        std::vector<Raw> raws;

        const auto& plates = tgtArmor->GetPlates();
        for (int i = 0; i < static_cast<int>(plates.size()); ++i) {
            if (plates[i].IsDestroyed()) continue;
            HitResult hr = LineSegmentIntersect(lp, lv, plates[i].localA, plates[i].localB);
            if (hr.hit) raws.push_back({hr.time, i, hr.localPoint});
        }

        if (!raws.empty()) {
            std::sort(raws.begin(), raws.end(),
                [](const Raw& a, const Raw& b) { return a.t < b.t; });
            const auto& first = raws[0];
            float speed = std::sqrt(m.getVelocity().x * m.getVelocity().x
                                  + m.getVelocity().y * m.getVelocity().y);
            bool detonateNow = false;

            if (first.t < 0.f) {
                detonateNow = true;
            } else if (first.t <= 1.f && speed > 0.0001f) {
                float distToHit = first.t * speed;
                if (distToHit <= m.m_contactStandoff) detonateNow = true;
            }

            if (detonateNow) {
                sf::Vector2f worldHit = tgtArmor->LocalToWorld(first.lp);
                sf::Vector2f flightDir = m.getVelocity();
                float len2 = flightDir.x * flightDir.x + flightDir.y * flightDir.y;
                if (len2 > 0.0001f) flightDir /= std::sqrt(len2);
                else flightDir = {1.f, 0.f};

                m.position = worldHit - flightDir * m.m_contactStandoff;

                sf::Vector2f armorVel = tgtArmor->GetVelocity();
                sf::Vector2f relVel = m.getVelocity() - armorVel;
                float relSpeed = std::sqrt(relVel.x * relVel.x + relVel.y * relVel.y);

                if (m.m_warhead) {
                    DamagePacket kineticDmg = m.m_warhead->onKineticImpact(
                        m.getTotalMass(), relSpeed);
                    if (kineticDmg.energy_J > 0.f || kineticDmg.impulse_Ns > 0.f) {
                        auto& plates = tgtArmor->GetPlates();
                        if (first.idx >= 0 && first.idx < static_cast<int>(plates.size())) {
                            ApplyDamageToPlate(plates[first.idx], kineticDmg);
                        }
                        m.destroy();  // 拦截弹碰撞后摧毁
                    } else {
                        auto expl = m.detonate(allTargets, m_missiles);
                        SoundEffectPlayer::getInstance().play("nuke", 600.f, 1.f);
                        m_explosions.push_back(expl);
                    }
                } else {
                    auto expl = m.detonate(allTargets, m_missiles);
                    SoundEffectPlayer::getInstance().play("nuke", 600.f, 1.f);
                    m_explosions.push_back(expl);
                }
            }
        }
    }

    // 子弹 vs 装甲
    CollisionSystem cs;

    std::function<bool(const Bullet&)> playerBulletFilter = [](const Bullet& b) {
        return b.getOwnerType() == 0;
    };
    auto hits_playerToEnemy = cs.ProcessFrameFiltered(m_bullets, enemyArmors, playerBulletFilter);
    for (const auto& hi : hits_playerToEnemy) {
        if (hi.moduleDestroyed && hi.moduleId >= 0) {
            auto* def = hi.armor->GetModuleDef(hi.moduleId);
            if (def) std::cout << "[ENEMY MODULE DESTROYED] "
                               << def->name << std::endl;
        }
    }

    std::function<bool(const Bullet&)> enemyBulletFilter = [](const Bullet& b) {
        return b.getOwnerType() != 0;
    };
    auto hits_enemyToPlayer = cs.ProcessFrameFiltered(m_bullets, playerArmorList, enemyBulletFilter);
    for (const auto& hi : hits_enemyToPlayer) {
        if (hi.moduleDestroyed && hi.moduleId >= 0) {
            auto* def = hi.armor->GetModuleDef(hi.moduleId);
            if (def) std::cout << "[PLAYER MODULE DESTROYED] "
                               << def->name << std::endl;
        }
        SoundEffectPlayer::getInstance().play("hit", 5.f, 5.f);
    }

}

// ============================================================
// cleanupDeadEntities
// ============================================================

void PlayingState::cleanupDeadEntities() {
    m_bullets.erase(std::remove_if(m_bullets.begin(), m_bullets.end(),
        [](const Bullet& b) { return !b.active; }), m_bullets.end());

    m_explosions.erase(std::remove_if(m_explosions.begin(), m_explosions.end(),
        [](const warHeadExplosion& e) { return e.isDead(); }), m_explosions.end());

    // ── 敌舰清理：清除导弹目标 + FireControl 锁定目标 ──
    for (auto it = m_enemies.begin(); it != m_enemies.end(); ) {
        if (it->isDead()) {
            // 清除指向该敌舰的导弹目标
            for (auto& m : m_missiles) {
                if (m.m_target == &(*it)) m.m_target = nullptr;
            }
            // 清除 FireControl 锁定目标
            if (m_playerShip && m_playerShip->fireControl().lockedShip() == &(*it)) {
                m_playerShip->fireControl().unlockShip();
            }
            it = m_enemies.erase(it);
        } else {
            ++it;
        }
    }

    // ── 导弹清理：死目标通知 + 悬空指针清除 ──
    for (auto& m : m_missiles) {
        if (m.isDead()) continue;
        if (m.m_target && m.m_target->isDead()) {
            if (m.isInterceptor()) {
                m.m_targetDied = true;   // 触发 3s 自毁倒计时（Missile::update 消费）
            }
            m.m_target = nullptr;        // 防悬空指针
        }
    }

    // ★ 在 erase 导弹之前，清理所有 FireControl 中指向死导弹的航迹
    //    此时导弹仍在 m_missiles 中，指针有效，isDead() 能安全判定
    if (m_playerShip) {
        m_playerShip->fireControl().cleanupDeadTracks();
    }
    for (auto& enemy : m_enemies) {
        if (!enemy.isDead()) {
            enemy.fireControl().cleanupDeadTracks();
        }
    }

    // ★ 批次状态更新（必须在 remove_if 之前：目标仍在列表中，指针有效）
    //    处理目标死亡导致的批次死亡（m_targetDied 刚被设好）
    if (m_playerShip)
        m_playerShip->fireControl().updateBatches(m_missiles);
    for (auto& enemy : m_enemies)
        if (!enemy.isDead())
            enemy.fireControl().updateBatches(m_missiles);

    // 甲片被外部击穿而死的导弹，补发破片云
    for (auto& m : m_missiles) {
        if (!m.isDestroyed() && m.isDead()) {
            m.destroy();
        }
    }
    m_missiles.remove_if([](const Missile& m) { return m.isDead(); });
}

// ============================================================
// 渲染
// ============================================================

void PlayingState::render(sf::RenderWindow& window) {
    window.setView(m_gameView);

    for (const auto& bullet  : m_bullets)    bullet.draw(window);
    for (const auto& exp     : m_explosions) exp.draw(window);
    m_particles.draw(window);
    m_playerShip->draw(window);

    for (auto& enemy : m_enemies) {
        enemy.draw(window);
        m_enemyAimBox.update(enemy.getPosition(), enemy.getVelocity());
        m_enemyAimBox.draw(window, m_currentZoom, *m_playerShip, m_mouseWorld);
    }

    m_impingement.draw(window);
    m_impingement.clear();

    m_simpleExhaust.drawBatch(window);
    m_simpleExhaust.clear();

    for (auto& m : m_missiles) {
        m.draw(window);
        if (m.ownerType == 1) {
            m_missileAimBox.update(m.getPosition(), m.getVelocity());
            m_missileAimBox.draw(window, m_currentZoom, *m_playerShip, m_mouseWorld);
        } else {
            m_myMissileAimBox.update(m.getPosition(), m.getVelocity());
            m_myMissileAimBox.draw(window, m_currentZoom, *m_playerShip, m_mouseWorld);
        }
    }

    m_myPosAimBox.draw(window, m_currentZoom, *m_playerShip, m_mouseWorld);
    m_lockIndicator.draw(window, m_currentZoom);     // ★ 锁定三角标
    m_mouseCrosshair.drawAt(window, m_currentZoom);

    for (const auto& bullet : m_bullets)
        bullet.addBloom(m_bloom);
    m_bloom.drawBatched(window);
    m_bloom.clear();

    window.setView(m_uiView);
    m_ui.render(window);
}
