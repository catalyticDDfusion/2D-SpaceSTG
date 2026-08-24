#include "PlayingState.h"
#include "PausedState.h"
#include "Game.h"
#include "StateMachine.h"
#include "WorldContext.h"
#include "../world/music.h"
#include "Utility.h"
#include "../world/effects.h"
#include "../world/aimBox.h"
#include "../world/ArmorCollision.h"
#include "../world/AreaDamage.h"
#include "../world/FireControl.h"
#include "../system/armor/ArmorSystem.h"
#include "../system/weapon/warhead/Warhead.h"
#include "../system/weapon/warhead/KineticWarhead.h"
#include "../system/weapon/warhead/NuclearWarhead.h"
#include "../shipyard/ShipConfigIO.h"
#include "../shipyard/ShipHardware.h"
#include "../world/ShipRenderer.h"
#include "../world/RenderLayer.h"
#include <cmath>
#include <algorithm>
#include <array>
#include <iostream>

namespace {

// 调试用：右键生成敌方核导弹（仅测试路径，非舰船配置）
const MissileAmmoType& DebugEnemyASM() {
    static const NuclearWarhead warhead(4.184e13f, 100.f);
    static const MissileAmmoType ammo = [] {
        MissileAmmoType def;
        def.name       = "HVAR(debug)";
        def.warheadDef = { WarheadDef::Kind::Nuclear,
                           &Materials::STEEL, 0.f,
                           4.184e13f, 100.f };
        def.warhead    = &warhead;   // 注入运行时战斗部实例
        return def;
    }();
    return ammo;
}

// 线段-线段求交（两个有限段）。复用 Cramer 法则 LineSegmentIntersect：第一次调用确保
// u∈[0,1]（在 b 段上），再校验 r.time∈[0,1]（在 a 段上）→ 双段都命中。平行/共线 → 不命中。
bool SegmentIntersect(sf::Vector2f a1, sf::Vector2f a2,
                      sf::Vector2f b1, sf::Vector2f b2, sf::Vector2f& outPoint) {
    HitResult r = LineSegmentIntersect(a1, a2 - a1, b1, b2);
    if (r.hit && r.time >= 0.f && r.time <= 1.f) {
        outPoint = r.localPoint;
        return true;
    }
    return false;
}

}  // namespace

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

    // ★ 新一局清空全局批次计数（防跨会话泄漏的计数压制拦截）
    FireControl::resetGlobalBatches();

    // ★ 玩家/敌舰配置：始终从 data/ships/*.txt 加载
    // doc 为成员持有——cfg 内 const char*（层名/弹种名）指向 strings 池，
    // 局部变量会在 initWorld 末尾销毁 → 悬空（A2）。
    {
        std::string ioErr;

        std::string pPlayer = ShipConfigIO::findShipFile("playerRemake");
        if (pPlayer.empty()) ioErr = "not found in data/ships, assets/ships, ../data/ships";
        else if (!ShipConfigIO::load(m_playerCfgDoc, pPlayer, &ioErr)) ioErr = pPlayer + ": " + ioErr;
        if (!ioErr.empty()) {
            std::cerr << "[ShipConfigIO] player ship load failed: " << ioErr << "\n";
            ioErr.clear();
        }
        std::string pEnemy = ShipConfigIO::findShipFile("enemy_standard");
        if (pEnemy.empty()) ioErr = "not found in data/ships, assets/ships, ../data/ships";
        else if (!ShipConfigIO::load(m_enemyCfgDoc, pEnemy, &ioErr)) ioErr = pEnemy + ": " + ioErr;
        if (!ioErr.empty()) {
            std::cerr << "[ShipConfigIO] enemy ship load failed: " << ioErr << "\n";
            ioErr.clear();
        }
        // 碰撞测试靶船（空壳，无模块/引擎/武器）
        m_targetLoaded = false;
        std::string pTarget = ShipConfigIO::findShipFile("target");
        if (pTarget.empty()) ioErr = "not found in data/ships, assets/ships, ../data/ships";
        else if (!ShipConfigIO::load(m_targetCfgDoc, pTarget, &ioErr)) ioErr = pTarget + ": " + ioErr;
        if (!ioErr.empty()) {
            std::cerr << "[ShipConfigIO] target ship load failed: " << ioErr << "\n";
            ioErr.clear();
        } else {
            m_targetLoaded = !m_targetCfgDoc.cfg.layers.empty();   // 至少有一层装甲才有效
        }
    }
    const ShipConfigIO::ShipDocument& playerDoc = m_playerCfgDoc;
    const ShipConfigIO::ShipDocument& enemyDoc  = m_enemyCfgDoc;

    m_playerShip = std::make_unique<ShipPlayer>(
        playerDoc.cfg,
        sf::Vector2f(800.f, 400.f), sf::Vector2f(0.f, 0.f));

    m_playerShip->setBloom(&m_bloom);
    m_playerShip->setParticles(&m_particles);

    // 绑定 PlayerCmd 能力 + 操控手感（来自配置）
    m_playerCmd.bindCapabilities(m_playerShip->getCapabilities());
    m_playerCmd.setControl(playerDoc.cfg.control);
    m_enemyCmd.bindCapabilities(ShipHardware::DeriveInstalled(enemyDoc.cfg));

    m_enemies.clear();
    // [测试] 生成 1 条敌舰，初始间距固定 500m（玩家正右侧）—— 暂时注释掉
    // m_enemies.emplace_back(enemyDoc.cfg,
    //                        m_playerShip->getPosition() + sf::Vector2f(500.f, 0.f),
    //                        sf::Vector2f(0.f, 0.f));
    // [碰撞测试] 生成空壳靶船，静止放在玩家右侧 400m，供冲撞验证
    if (m_targetLoaded) {
        m_enemies.emplace_back(m_targetCfgDoc.cfg,
                               m_playerShip->getPosition() + sf::Vector2f(400.f, 0.f),
                               sf::Vector2f(0.f, 0.f));
        std::cout << "[CollisionTest] target spawned at +400m right, stationary\n";
    }
    m_bullets.clear();
    m_fragments.clear();
    m_missiles.clear();

    m_bulletId = 0;
    m_currentZoom = 1.0f;
    m_gameView.setCenter(m_playerShip->getPosition());

    // 视野每帧由 update 按窗口像素设定；uiView 全窗 + 初次 UI 四角锚定 layout
    rebuildUiView();
    if (m_window) m_ui.layoutForWindow(*m_window);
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
    m_fragments.clear();
    m_missiles.clear();
    m_bulletId = 0;

    SoundEffectPlayer::getInstance().stopAllEffect();
}

// ============================================================
// rebuildUiView — 重置模糊 RT + 确保 uiView 全窗 viewport
// ============================================================
// uiView 尺寸/中心每帧在 update 中显式对齐窗口像素（固定像素四角锚定，不缩放），
// 此处只管 viewport 与 RT。gameView 每帧在 update 中按窗口像素 × zoom 重建。

void PlayingState::rebuildUiView() {
    if (!m_window) return;

    m_uiView.setViewport(sf::FloatRect({0.f, 0.f}, {1.f, 1.f}));

    // ★ 窗口尺寸变化后重建模糊 RT，使光晕/尾焰分辨率跟随窗口
    m_simpleExhaust.resetRT();
    m_bloom.resetRT();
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
            paused->setOnReturnToMenu([fsm = m_fsm, win = m_window]() {
                // 双 pop 会销毁 PlayingState，因此回调必须捕获常驻的
                // StateMachine* 与 RenderWindow*，绝不能捕获 this（悬垂）。
                fsm->pop();   // Paused
                fsm->pop();   // Playing
                Game::buildMainMenu(*fsm, *win);   // 复用 Game 的装配（含 Ship Editor）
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

        // F9 → 舰船渲染 / 旧线框调试 切换
        if (key->code == sf::Keyboard::Key::F9)
            ShipRenderer::toggleWireframe();
    }

    // 窗口拉伸
    if (event.is<sf::Event::Resized>()) {
        rebuildUiView();
        m_ui.layoutForWindow(window);
    }

    // 滚轮缩放
    if (const auto* mw = event.getIf<sf::Event::MouseWheelScrolled>()) {
        if (mw->wheel == sf::Mouse::Wheel::Vertical) {
            m_currentZoom *= (mw->delta > 0) ? 0.9f : 1.1f;
            if (m_currentZoom < 0.05f) m_currentZoom = 0.05f;
            if (m_currentZoom > 20.0f) m_currentZoom = 20.0f;
        }
    }

    // ★ 鼠标左键点击 → 锁定/解锁敌舰（前端 AimBox 屏幕空间判定）
    if (const auto* mb = event.getIf<sf::Event::MouseButtonPressed>()) {
        if (mb->button == sf::Mouse::Button::Left && m_playerShip && !m_playerShip->isDead()) {
            sf::Vector2i screenPos(mb->position.x, mb->position.y);
            Body* clicked = m_enemyAimBox.hitTest(screenPos);
            if (clicked && !clicked->isDead()) {
                m_playerShip->fireControl().lockShip(clicked);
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

            LaunchCommand testCmd{m_playerShip.get(),
                                   0.5f, FuzeMode::Contact, 200.f, 10.f};
            m_missiles.emplace_back(worldPos, initVel, 1,
                                     m_playerShip.get(), DebugEnemyASM(), testCmd);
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

    // 视图跟随：世界视图尺寸 = 窗口像素 × zoom（视野随窗口变大）；
    // uiView 显式对齐窗口像素（UI 坐标 = 窗口像素，固定大小不缩放）。
    m_gameView.setCenter(m_playerShip->getPosition());
    if (m_window) {
        sf::Vector2u ws = m_window->getSize();
        sf::Vector2f winSizeF(static_cast<float>(ws.x), static_cast<float>(ws.y));
        m_gameView.setSize(winSizeF * m_currentZoom);
        m_uiView.setSize(winSizeF);
        m_uiView.setCenter(winSizeF / 2.f);
        m_window->setView(m_gameView);
    }

    // ── ★ 新流程: 输入 → Cmd → 执行 → 物理 ──

    // 1. 采集输入
    InputSnapshot input = InputSnapshot::capture(deltaTime, *m_window);
    std::vector<UICommand> uiCmds = m_ui.getCommandQueue().drain();

    // ★ 预计算鼠标世界坐标（每帧一次，后续消费者复用）
    m_mouseWorld = m_window->mapPixelToCoords(input.mousePixel, m_gameView);

    // 2. PlayerCmd 生成 ShipCommand
    ShipCommand playerCmd = m_playerCmd.build(input, uiCmds);

    // ★ FireControl：同步鼠标指向（核拦截弹瞄准方向）
    m_playerShip->fireControl().setNukeAim(m_mouseWorld);

    // ★ 锁定目标死亡 → 自动解锁
    {
        Body* locked = m_playerShip->fireControl().lockedShip();
        if (locked && locked->isDead()) {
            m_playerShip->fireControl().unlockShip();
        }
    }

    // 枪瞄准点：复用预计算的世界坐标
    playerCmd.fireGun.aimPoint = m_mouseWorld;
    playerCmd.aimPoint         = m_mouseWorld;   // ★ 常开瞄准点同样用世界坐标 (驱动炮管预转)

    // 3. 玩家: 设状态 → 物理积分 → 开火（开火用积分后炮口，消除子弹出生点滞后）
    std::vector<TelemetrySnapshot::Feedback> results =
        m_playerShip->executeCommand(playerCmd, deltaTime);
    m_playerShip->updatePhysics(deltaTime);
    {
        auto fireRes = m_playerShip->fireWeapons(
            playerCmd, deltaTime, m_bullets, m_missiles, m_bulletId);
        results.insert(results.end(), fireRes.begin(), fireRes.end());
    }

    // 4. 敌人: EnemyCmd → 设状态 → 物理积分 → 开火
    for (auto& enemy : m_enemies) {
        if (enemy.isDead()) continue;

        enemy.setParticles(&m_particles);
        enemy.setExhaustRenderer(&m_simpleExhaust);

        // ── AI 关闭（碰撞测试）：靶船不推进/不旋转/不开火，静止当靶 ──
        // m_enemyCmd.bindCapabilities(enemy.getCapabilities());
        // TelemetrySnapshot selfSnap = enemy.snapshot();
        // ShipCommand enemyCmd = m_enemyCmd.build(
        //     selfSnap,
        //     m_playerShip->getPosition(),
        //     m_playerShip->getVelocity(),
        //     enemy.getBulletSpeed(),
        //     deltaTime,
        //     enemy.enemyNavParams);
        ShipCommand enemyCmd{};   // 空指令

        enemy.executeCommand(enemyCmd, deltaTime);   // 空指令 → 无旋转力矩
        enemy.updatePhysics(deltaTime);
        enemy.fireWeapons(enemyCmd, deltaTime, m_bullets, m_missiles, m_bulletId);
    }

    // ★ 引擎限幅回读：将衰减后的 k 同步回 PlayerCmd
    m_playerCmd.syncAfterburner(m_playerShip->m_cmdAfterburner);

    // ── 碰撞 (必须在弹丸 update 之前：射线从 pre-move 位置出发) ──
    processCollisions(deltaTime);

    // ── 船-船撞击 (冲量在物理积分后施加 → 下一帧生效的反冲) ──
    processShipCollisions(deltaTime);

    // ── 子弹/破片/导弹/粒子更新 ──
    for (auto& bullet  : m_bullets)   bullet.update(deltaTime);
    for (auto& frag    : m_fragments) frag.update(deltaTime);
    for (auto& missile : m_missiles) {
        missile.setParticles(&m_particles);
        missile.update(deltaTime);
    }

    // 给导弹注入尾焰
    for (auto& missile : m_missiles) {
        missile.setExhaustRenderer(&m_simpleExhaust);
    }

    m_particles.update(deltaTime);
    SoundEffectPlayer::getInstance().update();

    // ── 自身位置指示器 ──
    m_myPosAimBox.update(m_playerShip->getPosition(), m_playerShip->getVelocity());

    // ── 核弹手动引爆（空格）：在当前位置空爆己方驾束核弹 ──
    if (m_playerShip->consumeDetonateNuke()) {
        detonateBeamNukes();
    }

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
    TelemetrySnapshot snap = m_playerShip->snapshot();
    snap.lastFeedbacks = results;
    m_ui.update(snap);
}

// ============================================================
// processCollisions — 不变, 只更新类型名
// ============================================================

// ============================================================
// detonateBeamNukes — 空格引爆己方驾束核弹（当前位置空爆）
// ============================================================

void PlayingState::detonateBeamNukes() {
    // 构建全目标装甲列表（玩家 + 敌舰 + 双方导弹）
    std::vector<ArmorSystem*> targets;
    if (m_playerShip && !m_playerShip->isDead())
        targets.push_back(&m_playerShip->armor);
    for (auto& e : m_enemies)
        if (!e.isDead())
            targets.push_back(&e.armor);
    for (auto& m : m_missiles)
        if (!m.isDead())
            targets.push_back(&m.getArmor());

    // 引爆所有己方驾束核弹（ownerType==0 且无跟踪目标 → 手动空爆）
    for (auto& m : m_missiles) {
        if (m.isDead()) continue;
        if (m.ownerType != 0) continue;   // 只引爆己方
        if (m.m_target) continue;         // 有跟踪目标的导弹不归空格管
        if (!m.m_warhead) continue;
        m.detonate(targets, m_missiles);
    }
}

void PlayingState::processCollisions(float dt) {
    // ★ 弹射物(破片/动能杆)曳光半宽: 按尺寸分配, 上限 = 子弹曳光(4)的一半
    static constexpr float PROJ_TRACER_SCALE = 80.f;   // 半宽 = 半径 × 80
    static constexpr float PROJ_TRACER_MIN   = 0.5f;
    static constexpr float PROJ_TRACER_MAX   = 2.f;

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

        // ── 近炸（动能弹不近炸：动能永远碰炸蜕皮，无爆炸视觉）──
        if (m.m_fuze == FuzeMode::Proximity && !(m.m_warhead && m.m_warhead->isKinetic())) {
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
                m.detonate(allTargets, m_missiles);
                hit = true;
            }
        }

        if (hit) continue;

        // ── 碰炸：Swept AABB 粗筛（半宽 = max(2×弹长, |v*dt|)）──
        sf::FloatRect missileAABB = m.GetSweptAABB(dt);

        auto opt = missileAABB.findIntersection(tgtArmor->GetAABB());
        if (!opt.has_value()) continue;

        sf::Vector2f lp  = tgtArmor->WorldToLocal(m.getPosition());
        sf::Vector2f lp2 = tgtArmor->WorldToLocal(m.getPosition() + m.getVelocity());
        sf::Vector2f lv  = lp2 - lp;

        struct Raw { float t; int idx; sf::Vector2f lp; };
        // ★ 栈上定长缓冲：避免每颗导弹堆分配 + sort
        std::array<Raw, 16> rawBuf;
        int nRaw = 0;

        const auto& plates = tgtArmor->GetPlates();
        for (int i = 0; i < static_cast<int>(plates.size()); ++i) {
            if (plates[i].IsDestroyed()) continue;
            HitResult hr = LineSegmentIntersect(lp, lv, plates[i].localA, plates[i].localB);
            if (hr.hit && nRaw < 16) rawBuf[nRaw++] = {hr.time, i, hr.localPoint};
        }

        if (nRaw > 0) {
            std::sort(rawBuf.begin(), rawBuf.begin() + nRaw,
                [](const Raw& a, const Raw& b) { return a.t < b.t; });
            const auto& first = rawBuf[0];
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

                if (m.m_warhead && m.m_warhead->isKinetic()) {
                    // ★ 动能弹即导弹本体：命中后蜕皮成"等宽铁柱"投射物，走 CollisionSystem 子弹管线。
                    //   宽度 = 弹体宽(bodyWidth)；有效厚度由当前总质量反推: 厚度 = 总质量/(截面积·密度)。
                    const auto* kw = static_cast<const KineticWarhead*>(m.m_warhead);
                    float angle = std::atan2(flightDir.y, flightDir.x) * 180.f / 3.14159265f;
                    float radius = m.getBodyWidth() * 0.5f;
                    float length = m.getTotalMass()
                                 / (3.14159265f * radius * radius * kw->projMaterial->density);
                    m_bullets.emplace_back(
                        worldHit,
                        m.getVelocity(),
                        m_bulletId++,
                        kw->projMaterial,
                        radius,
                        length,
                        m.ownerType,
                        sf::Color::White,
                        angle,
                        0.5f,
                        std::clamp(radius * PROJ_TRACER_SCALE,
                                   PROJ_TRACER_MIN, PROJ_TRACER_MAX)
                    );
                    m.destroy();
                } else {
                    m.detonate(allTargets, m_missiles);
                }
            }
        }
    }

    // 子弹 vs 装甲
    CollisionSystem cs;

    std::function<bool(const Bullet&)> playerBulletFilter = [](const Bullet& b) {
        return b.getOwnerType() == 0;
    };
    auto hits_playerToEnemy = cs.ProcessFrameFiltered(m_bullets, enemyArmors, playerBulletFilter, dt);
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
    auto hits_enemyToPlayer = cs.ProcessFrameFiltered(m_bullets, playerArmorList, enemyBulletFilter, dt);
    for (const auto& hi : hits_enemyToPlayer) {
        if (hi.moduleDestroyed && hi.moduleId >= 0) {
            auto* def = hi.armor->GetModuleDef(hi.moduleId);
            if (def) std::cout << "[PLAYER MODULE DESTROYED] "
                               << def->name << std::endl;
        }
        SoundEffectPlayer::getInstance().play("hit", 5.f, 5.f);
    }

    // ============================================================
    // ★ 破片生成 (来自 ArmorFragmentation 物理模型)
    // ============================================================
    // 合并两路命中结果
    auto allHits = hits_playerToEnemy;
    allHits.insert(allHits.end(), hits_enemyToPlayer.begin(), hits_enemyToPlayer.end());

    static constexpr float MASS_SIGMA   = 0.7f;         // log10 空间 σ (放宽质量随机范围)
    static constexpr float LIFETIME_K   = 0.003f;       // lifetime = k * √E_kinetic (系数缩 10 倍砍寿命)
    static constexpr float MIN_MASS_KG  = 5e-6f;        // 0.005g 下限
    static constexpr int   MAX_FRAGS    = 300;           // 全局破片上限
    static constexpr float FRAG_SPAWN_OFFSET_M = 0.01f; // 出生点沿速度外移 1cm, 避开 t=0 自击

    for (const auto& hi : allHits) {
        if (!hi.projMaterial || !hi.plateMaterial || hi.impactSpeed_mps < 1.f) continue;

        // 能量阈值: <20J 不生成
        float projMass = hi.projMaterial->density * 3.14159265f
                       * hi.projRadius_m * hi.projRadius_m * hi.projLength_m;
        float eImpact = 0.5f * projMass * hi.impactSpeed_mps * hi.impactSpeed_mps;
        if (eImpact < 20.f) continue;

        // 已达上限，跳过
        if (static_cast<int>(m_fragments.size()) >= MAX_FRAGS) break;

        const auto& result = hi.fragOutput;

        // ── 破片生成辅助 lambda ──
        auto spawnFrags = [&](int count, float medianMass, float medianVel,
                              float coneAngle, sf::Vector2f baseDir,
                              int ownerType) {
            if (count <= 0 || medianMass <= 0.f || medianVel <= 0.f) return;

            float sigmaAngle = coneAngle / 2.f;   // 2σ = coneAngle (锥内散布更宽, clamp 保留)
            std::normal_distribution<float> angleDist(0.f, sigmaAngle);
            std::lognormal_distribution<float> massDist(
                std::log(medianMass), MASS_SIGMA);
            std::normal_distribution<float> velDist(medianVel, medianVel * 0.35f);

            for (int i = 0; i < count; ++i) {
                if (static_cast<int>(m_fragments.size()) >= MAX_FRAGS) break;

                float m = massDist(m_rng);
                // 质量截断
                if (m < std::max(medianMass * 0.1f, MIN_MASS_KG)) continue;

                float ang = std::clamp(angleDist(m_rng), -coneAngle, coneAngle);
                float vel = std::max(velDist(m_rng), 10.f);

                // 旋转 baseDir ±ang
                float c = std::cos(ang), s = std::sin(ang);
                sf::Vector2f dir(
                    baseDir.x * c - baseDir.y * s,
                    baseDir.x * s + baseDir.y * c);

                sf::Vector2f fragVel = dir * vel + hi.armor->GetVelocity();

                // 寿命 ∝ √E
                float eFrag = 0.5f * m * vel * vel;
                float lifetime = std::clamp(LIFETIME_K * std::sqrt(eFrag), 0.05f, 3.0f);

                // 颜色：按速度从暗红到亮黄
                float speedRatio = std::clamp(vel / 3000.f, 0.f, 1.f);
                sf::Color fragColor(
                    static_cast<uint8_t>(200 + 55 * speedRatio),
                    static_cast<uint8_t>(80 + 140 * speedRatio),
                    static_cast<uint8_t>(20 + 40 * speedRatio));

                // 碎片近似球形: L≈R≈∛(m/ρ)
                float fragR = std::cbrt(m / hi.plateMaterial->density);
                // ★ 生成点沿自身速度方向外移 FRAG_SPAWN_OFFSET_M:
                //    扫掠线起点移出出生甲板平面 → 出生板交叉落在 t<0 被 [0,1] 窗口排除,
                //    避免破片当帧与出生甲板 t=0 自击被吞掉
                sf::Vector2f spawnPos = hi.worldPoint + dir * FRAG_SPAWN_OFFSET_M;
                m_fragments.emplace_back(
                    spawnPos, fragVel, m_bulletId++,
                    hi.plateMaterial, fragR, fragR,
                    ownerType, fragColor, -1e9f, lifetime,
                    std::clamp(fragR * PROJ_TRACER_SCALE,
                               PROJ_TRACER_MIN, PROJ_TRACER_MAX));
            }

        };

        // ── 前向喷射 (反弹回射击者方向) ──
        sf::Vector2f backDir = -hi.incomingDir;  // 反方向
        spawnFrags(result.ejectaCountForward,
                   result.ejectaMedianMass_kg,
                   result.ejectaVelocity_mps,
                   result.ejectaAngleForward_rad,
                   backDir, hi.ownerType);

        // ── 后向喷射 (穿透后向内飞) ──
        if (result.ejectaCountBackward > 0) {
            spawnFrags(result.ejectaCountBackward,
                       result.ejectaMedianMass_kg,
                       result.ejectaVelocity_mps,
                       result.ejectaAngleBackward_rad,
                       hi.incomingDir, hi.ownerType);
        }

        // ── 崩落 (未穿透时, 背板向内飞) ──
        if (result.hasSpall && result.spallCount > 0) {
            spawnFrags(result.spallCount,
                       result.spallMass_kg / static_cast<float>(result.spallCount),
                       result.spallVelocity_mps,
                       result.spallAngle_rad,
                       hi.incomingDir, hi.ownerType);
        }
    }

    // ── 破片 vs 装甲 (同帧碰撞) ──
    if (!m_fragments.empty()) {
        CollisionSystem fragCs;
        std::function<bool(const Bullet&)> fragFilter = [](const Bullet&) { return true; };
        fragCs.ProcessFrameFiltered(m_fragments, enemyArmors, fragFilter, dt);
        fragCs.ProcessFrameFiltered(m_fragments, playerArmorList, fragFilter, dt);
    }

}

// ============================================================
// processShipCollisions — 船-船撞击：甲片求交 + 冲量分配
// ============================================================
// 简单版（未来迭代）：每个碰撞(一次船-船撞击事件)在接触点对两船施加
// 大小 = 相对速度 × 1e8 的冲量，方向沿接近相对速度（把两船推开）。
// 逐对甲片求交聚合所有接触点，只施加一次冲量（防多板叠加爆炸），
// 但每对命中甲片各自扣减碰撞韧性（耗尽 → 整板塌）。
void PlayingState::processShipCollisions(float dt) {
    (void)dt;
    if (!m_playerShip || m_playerShip->isDead()) return;
    ArmorSystem* pa = m_playerShip->getArmorSystem();
    if (!pa) return;

    const int playerFaction = m_playerShip->getCollisionType();

    for (auto& enemy : m_enemies) {
        if (enemy.isDead()) continue;
        if (enemy.getCollisionType() * playerFaction >= 0) continue;  // 同阵营不相撞
        ArmorSystem* ea = enemy.getArmorSystem();
        if (!ea) continue;

        // ── AABB 粗筛 ──
        if (!pa->GetAABB().findIntersection(ea->GetAABB()).has_value()) continue;

        // ── 接近门 + 相对速度（玩家相对敌舰）──
        sf::Vector2f relPos = enemy.getPosition() - m_playerShip->getPosition();
        sf::Vector2f relVel = m_playerShip->getVelocity() - enemy.getVelocity();
        if (relPos.x * relVel.x + relPos.y * relVel.y <= 0.f) continue;  // 分离/未靠近 → 跳过
        float relSpeed = std::sqrt(relVel.x * relVel.x + relVel.y * relVel.y);
        if (relSpeed < 1e-3f) continue;
        sf::Vector2f dir = -relVel / relSpeed;   // 撞击反冲方向（玩家被推离敌舰）

        // ── 逐对甲片求交，聚合接触点 + 扣碰撞韧性 ──
        sf::Vector2f contactSum(0.f, 0.f);
        int nContacts = 0;
        auto& pPlates = pa->GetPlates();
        auto& ePlates = ea->GetPlates();
        for (int i = 0; i < static_cast<int>(pPlates.size()); ++i) {
            auto& pp = pPlates[i];
            if (pp.IsDestroyed() || pp.collisionHealth <= 0) continue;
            sf::Vector2f pa1 = pa->LocalToWorld(pp.localA);
            sf::Vector2f pa2 = pa->LocalToWorld(pp.localB);
            for (int j = 0; j < static_cast<int>(ePlates.size()); ++j) {
                auto& ep = ePlates[j];
                if (ep.IsDestroyed() || ep.collisionHealth <= 0) continue;
                sf::Vector2f ea1 = ea->LocalToWorld(ep.localA);
                sf::Vector2f ea2 = ea->LocalToWorld(ep.localB);
                sf::Vector2f contact;
                if (!SegmentIntersect(pa1, pa2, ea1, ea2, contact)) continue;
                contactSum += contact;
                ++nContacts;
                if (--pp.collisionHealth <= 0) pa->CrumplePlate(i);
                if (--ep.collisionHealth <= 0) ea->CrumplePlate(j);
            }
        }

        if (nContacts == 0) continue;

        // ── 施加一次冲量（作用点在全部接触点的质心）──
        sf::Vector2f contact = contactSum / static_cast<float>(nContacts);
        float jMag = relSpeed * 4e5f;                 // ★ 简单版：J = 相对速度 × 1e8（未来迭代）
        sf::Vector2f J = dir * jMag;
        m_playerShip->applyImpulseAt( J, contact);
        enemy.applyImpulseAt(-J, contact);
    }
}

// ============================================================
// cleanupDeadEntities
// ============================================================

void PlayingState::cleanupDeadEntities() {
    m_bullets.erase(std::remove_if(m_bullets.begin(), m_bullets.end(),
        [](const Bullet& b) { return !b.active; }), m_bullets.end());

    m_fragments.erase(std::remove_if(m_fragments.begin(), m_fragments.end(),
        [](const Bullet& f) { return !f.active; }), m_fragments.end());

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
    // ★ 相机在物理更新后、绘制前对准舰船当前位置（消除"相机滞后一帧"导致的
    //   高速度画面抖动）：update 开头的 setCenter 供鼠标世界映射用，此处用最新位置。
    m_gameView.setCenter(m_playerShip->getPosition());
    window.setView(m_gameView);

    // ══ RenderLayer::ShipBody — 船体（不透明填充+甲带），在玩法元素背面 ══
    m_playerShip->draw(window);                      // 玩家船（尾焰已拆出，见 WorldEffect）

    m_enemyAimBox.beginHitFrame();
    for (auto& enemy : m_enemies) {
        enemy.draw(window);
        m_enemyAimBox.update(enemy.getPosition(), enemy.getVelocity(), &enemy);
        // 记录屏幕坐标供点击命中检测（Targeting 层绘制时使用缓存）
        m_enemyAimBox.feedHitTarget(
            sf::Vector2f(window.mapCoordsToPixel(enemy.getPosition())));
    }

    // ══ RenderLayer::WorldEffect — 子弹/碎片/爆炸/粒子/尾焰/导弹（船体之上）══
    for (const auto& bullet  : m_bullets)    bullet.draw(window);
    for (const auto& frag    : m_fragments)  frag.draw(window);
    m_particles.draw(window);

    m_playerShip->drawExhaust(window);               // 玩家尾焰置于船体之上

    m_impingement.draw(window);
    m_impingement.clear();

    m_simpleExhaust.drawBatch(window);
    m_simpleExhaust.clear();

    for (auto& m : m_missiles) {                     // 导弹本体（瞄准框绘制在 Targeting 层）
        m.draw(window);
    }

    // ══ RenderLayer::Targeting — 瞄准框/锁定标记/己方位置/准星（世界最上层）══
    // ★ AimBox::draw 用单目标 targetPos/targetVel（update 设置，非命中缓存），
    //   因此每帧绘制前必须重设目标，否则所有框会叠在最后遍历的敌人/导弹上。
    for (auto& enemy : m_enemies) {
        m_enemyAimBox.update(enemy.getPosition(), enemy.getVelocity(), &enemy);
        if (m_playerShip->fireControl().lockedShip() == &enemy)
            m_enemyAimBox.drawLockMarker(window, m_currentZoom);
        m_enemyAimBox.draw(window, m_currentZoom, *m_playerShip, m_mouseWorld);
    }
    for (auto& m : m_missiles) {
        if (m.ownerType == 1) {
            m_missileAimBox.update(m.getPosition(), m.getVelocity());
            m_missileAimBox.draw(window, m_currentZoom, *m_playerShip, m_mouseWorld);
        } else {
            m_myMissileAimBox.update(m.getPosition(), m.getVelocity());
            m_myMissileAimBox.draw(window, m_currentZoom, *m_playerShip, m_mouseWorld);
        }
    }
    m_myPosAimBox.draw(window, m_currentZoom, *m_playerShip, m_mouseWorld);
    m_mouseCrosshair.drawAt(window, m_currentZoom);

    // ══ RenderLayer::Bloom — 批量光晕（additive，最后叠加）══
    for (const auto& bullet : m_bullets)
        bullet.addBloom(m_bloom);
    for (const auto& frag : m_fragments)
        frag.addBloom(m_bloom);
    m_bloom.drawBatched(window);
    m_bloom.clear();

    // ══ RenderLayer::UI ══
    window.setView(m_uiView);
    m_ui.render(window);
}
