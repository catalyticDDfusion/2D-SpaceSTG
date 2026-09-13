#include "PlayingState.h"
#include "PausedState.h"
#include "Game.h"
#include "StateMachine.h"
#include "WorldContext.h"
#include "../world/music.h"
#include "Utility.h"
#include "GameSettings.h"
#include "../world/effects.h"
#include "../world/aimBox.h"
#include "../world/AreaDamage.h"
#include "../world/ShipShipCollision.h"
#include "../world/SolidImpact.h"
#include "../world/exhaust.h"
#include "../world/FireControl.h"
#include "../world/ScreenFlash.h"
#include "../system/armor/ArmorSystem.h"
#include "../shipyard/ShipConfigIO.h"
#include "../shipyard/ShipHardware.h"
#include "../levels/LevelDef.h"
#include "../world/ShipRenderer.h"
#include "../world/RenderLayer.h"
#include <cmath>
#include <algorithm>
#include <array>
#include <iostream>
#include <string>
#include <cstdio>

// ============================================================
// 编译开关：鼠标 look-ahead 阻尼相机
// ============================================================
// ★ 当前：已启用；实际是否生效与强度由设置页（GameSettings）运行时控制。
//   注释掉下面一行即回到硬跟随（相机手感尚未定稿，保留开关便于随时对比）。
#define ENABLE_MOUSE_CAMERA_LOOKAHEAD

namespace {

#ifdef ENABLE_MOUSE_CAMERA_LOOKAHEAD
// 相机阻尼时间常数（look-ahead 强度改由 GameSettings 运行时配置）
constexpr float CAM_DAMP_TAU = 0.18f;  // 阻尼时间常数（秒，越大越慢）
#endif

// 调试用：右键生成敌方核导弹（仅测试路径，非舰船配置）
const MissileAmmoType& DebugEnemyASM() {
    static const MissileAmmoType ammo = [] {
        MissileAmmoType def;
        def.name       = "HVAR(debug)";
        def.warheadDef = { WarheadDef::Kind::Nuclear,
                           &Materials::STEEL, 0.f,
                           4.184e13f, 100.f };
        return def;
    }();
    return ammo;
}

// ── 按文件名 key 加载一份舰船文档（玩家/敌舰共用）──
// doc 必须由调用方长期持有：cfg 内的 const char* 指向 doc.strings，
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

// 教学步骤提示的纵向位置（UI 视图像素空间，y 自顶向下；顶部居中，避开 HUD 面板）
constexpr float kStepTextY = 90.f;

// 结算定格延迟（秒）：判定结束后世界再正常跑这么久（余韵：让最后的爆炸/漂移播完），
// 到点即定格，然后才画结算面板。
constexpr float kEndFreezeDelay_s = 1.f;

}  // namespace

// ============================================================
// 构造
// ============================================================

PlayingState::PlayingState() {
    // 教学步骤提示：显示当前步文字，该步完成即换成下一步（指针在 LevelDirector 里前移）
    m_levelStepText.setText("");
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

void PlayingState::initWorld() {
    destroyWorld();

    // ★ 新一局清空全局批次计数（防跨会话泄漏的计数压制拦截）
    FireControl::resetGlobalBatches();

    // ★ 关卡数据：id 由 Game 在 push 前设置；玩家与敌舰一律按表生成
    const Levels::LevelDef* level = Levels::findLevel(m_levelId);
    if (!level) {
        std::cerr << "[Level] unknown level id: " << m_levelId << "\n";
        return;
    }

    // 推进器绑定本关并清空上局的锁存/指针。
    // level 指向进程级 static 表，存活期覆盖本状态，可安全持有裸指针。
    m_levelDirector.reset(*level);

    // 结算数据归零：本状态可能被复用重开，上一局的战损不能带进本局。
    m_elapsed_s   = 0.f;
    m_levelResult = Levels::LevelResult{};
    m_endDelay_s  = 0.f;
    m_worldFrozen = false;
    m_endTriggered = false;
    m_playerLost   = false;

    // ★ 玩家船配置：从 data/ships/*.txt 加载
    // doc 为成员持有——cfg 内 const char*（层名/弹种名）指向 strings 池，
    // 局部变量会在 initWorld 末尾销毁 → 悬空（A2）。
    // 加载失败也照常构造（用默认 cfg），与关卡数据接管前的行为一致。
    loadShipDoc(m_playerCfgDoc, level->player.shipFile);
    const ShipConfigIO::ShipDocument& playerDoc = m_playerCfgDoc;

    m_playerShip = std::make_unique<ShipPlayer>(
        playerDoc.cfg, level->player.pos, level->player.vel);

    // 出生朝向（构造后立刻设：装甲位姿/渲染枢轴都由 angle 推导）
    m_playerShip->setSpawnAngle(level->player.angleDeg);

    m_playerShip->setBloom(&m_bloom);
    m_playerShip->setParticles(&m_particles);
    // 玩家尾焰(JetExhaust) 需要敌舰遮挡列表: 指向本状态成员(每帧 update 重建)
    m_playerShip->m_propulsion.setExhaustOccluders(&m_exhaustOccluders);

    // 核爆白屏的观察点（首帧就位；之后每帧在 update 里跟随玩家）
    ScreenFlash::getInstance().setObserver(m_playerShip->getPosition());

    // ★ 关卡初始化选项：反应堆热启 —— 开局即 FLANK(COMBAT) 档 + 预加压到
    //   20 keV / 200 MPa（跳过 STARTUP 冷堆爬升，首帧就是满功率推力与尾焰）。
    //   ★ 必须放在 ShipPlayer 构造【之后】：构造链里的 m_propulsion.init() 会把引擎置回 SHUTDOWN。
    if (level->init.reactorHotStart)
        m_playerShip->m_propulsion.cmdHotFlank();

    // 绑定 PlayerCmd 能力 + 操控手感（来自配置）
    m_playerCmd.bindCapabilities(m_playerShip->getCapabilities());
    m_playerCmd.setControl(playerDoc.cfg.control);

    // ── 敌舰编队：由关卡表数据生成（空数组 = 空场）──
    // 每条敌舰一份文档——不同 prefab 的字符串各归自己的 strings 池。
    m_enemies.clear();
    m_enemyCfgDocs.clear();
    m_enemyCfgDocs.resize(level->enemies.size());   // 先定容：此后不再扩容，strings 元素地址稳定
    for (std::size_t i = 0; i < level->enemies.size(); ++i) {
        const Levels::LevelSpawn& spawn = level->enemies[i];
        ShipConfigIO::ShipDocument& doc = m_enemyCfgDocs[i];
        if (!loadShipDoc(doc, spawn.shipFile)) continue;   // 加载失败 → 不生成该舰

        m_enemies.emplace_back(doc.cfg, spawn.pos, spawn.vel);
        // 出生朝向：敌舰 ctor 末尾已 sync 过一次，故必须在其之后再设并重同步
        m_enemies.back().setSpawnAngle(spawn.angleDeg);
        // 敌舰火控锁定玩家 —— ASM 投送的目标来源（triggerASM 要求 m_lockedShip）。
        // 玩家死亡只变残骸不 erase，指针长期有效；玩家死后 triggerASM 由 isDead 自行拦下。
        m_enemies.back().fireControl().lockShip(m_playerShip.get());
    }

    // 敌 AI 能力：每帧在 update 的敌人循环内按舰重绑；此处先绑首舰，
    // 保证空列表以外的情形在首帧 update 前已有有效能力集。
    if (!m_enemies.empty())
        m_enemyCmd.bindCapabilities(m_enemies.front().getCapabilities());
    m_bullets.clear();
    m_fragments.clear();
    m_missiles.clear();

    m_bulletId = 0;
    m_currentZoom = 1.0f;
    m_camOffset = sf::Vector2f(0.f, 0.f);
    m_gameView.setCenter(m_playerShip->getPosition());

    // 视野每帧由 update 按窗口像素设定；uiView 全窗 + 初次 UI 四角锚定 layout
    rebuildUiView();
    if (m_window) m_ui.layoutForWindow(*m_window);

    // 结算面板「Return to Menu」：pop 本状态后回主菜单
    // （捕获常驻的 fsm/window，绝不捕获 this —— pop 会销毁本状态）
    m_endPanel.setOnReturnToMenu([fsm = m_fsm, win = m_window]() {
        if (!fsm) return;
        fsm->pop();                        // Playing
        Game::buildMainMenu(*fsm, *win);   // 回主菜单（复用 Game 装配）
    });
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
    // ★ 窗口拉伸必须【最先处理、且不受定格早退影响】（同 PausedState 思路）：
    //   结算定格期间 update() 会早退，m_uiView / m_gameView 尺寸若不在这里刷新，
    //   就会停在旧尺寸 → 面板与 HUD 被拉伸、内容不跟窗口。
    if (event.is<sf::Event::Resized>()) {
        rebuildUiView();                     // uiView viewport + 模糊 RT 重建（分辨率跟随窗口）
        m_ui.layoutForWindow(window);        // HUD 四角锚定重排
        m_endPanel.layoutForWindow(window);  // 结算面板重排（楔形/文字/飞入距离全按新尺寸算）
        const sf::Vector2u ws = window.getSize();
        const sf::Vector2f winSizeF(static_cast<float>(ws.x), static_cast<float>(ws.y));
        m_gameView.setSize(winSizeF * m_currentZoom);   // 定格期间 update 不跑，世界 view 也得跟
    }

    // 结算定格：Esc / 结算面板 Return to Menu → 回主菜单；其余事件转发给结算面板
    if (m_worldFrozen) {
        if (event.is<sf::Event::KeyPressed>()) {
            const auto& key = event.getIf<sf::Event::KeyPressed>();
            if (key->code == sf::Keyboard::Key::Escape && m_fsm) {
                StateMachine* fsm = m_fsm;
                sf::RenderWindow* win = m_window;
                fsm->pop();                        // Playing
                Game::buildMainMenu(*fsm, *win);
                return;
            }
        }
        m_endPanel.handleEvent(event, window);
        return;
    }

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

    // 滚轮缩放
    if (const auto* mw = event.getIf<sf::Event::MouseWheelScrolled>()) {
        if (mw->wheel == sf::Mouse::Wheel::Vertical) {
            m_currentZoom *= (mw->delta > 0) ? 0.9f : 1.1f;
            if (m_currentZoom < 0.05f) m_currentZoom = 0.05f;
            if (m_currentZoom > 20.0f) m_currentZoom = 20.0f;
        }
    }

    // ★ 鼠标右键点击 → 锁定/解锁敌舰（前端 AimBox 屏幕空间判定）
    //   左键是开火（PlayerCmd::buildGunCmd 读 mouseLeft），锁定让位给右键，两者不再抢同一个键。
    if (const auto* mb = event.getIf<sf::Event::MouseButtonPressed>()) {
        if (mb->button == sf::Mouse::Button::Right && m_playerShip && !m_playerShip->isDead()) {
            sf::Vector2i screenPos(mb->position.x, mb->position.y);
            Body* clicked = m_enemyAimBox.hitTest(screenPos);
            if (clicked && !clicked->isDead()) {
                m_playerShip->fireControl().lockShip(clicked);
            }
        }
    }

    // 测试: 中键生成敌方导弹（原绑右键，右键改作锁定后挪到中键）
    if (const auto* mb = event.getIf<sf::Event::MouseButtonPressed>()) {
        if (mb->button == sf::Mouse::Button::Middle && m_playerShip && !m_playerShip->isDead()) {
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

    // 核爆白屏的观察点 = 玩家位置（峰值在引爆瞬间取用）。
    // ★ 白幕的时间轴在 ScreenFlash 内部走墙上时钟，这里不推进 ——
    //   所以暂停 / 结算定格时白幕也能正常散尽。
    ScreenFlash::getInstance().setObserver(m_playerShip->getPosition());

    // ★ 结算定格：世界整体停摆 —— 不采输入、不积分、不推进判定、不刷 HUD。
    //   render 每帧照常跑（面板就是它画的），状态全部停在定格那一刻。
    if (m_worldFrozen) {
        m_endPanel.update(deltaTime);   // 冻结后世界停摆，但仍推进结算面板飞入动画
        return;
    }

    // 1. 采集输入（鼠标像素用于相机 look-ahead 与瞄准）
    InputSnapshot input = InputSnapshot::capture(deltaTime, *m_window);

    // 视图跟随：世界视图尺寸 = 窗口像素 × zoom（视野随窗口变大）；
    // uiView 显式对齐窗口像素（UI 坐标 = 窗口像素，固定大小不缩放）。
    if (m_window) {
        const sf::Vector2u ws = m_window->getSize();
        const sf::Vector2f winSizeF(static_cast<float>(ws.x), static_cast<float>(ws.y));
        const sf::Vector2f viewSize = winSizeF * m_currentZoom;

#ifdef ENABLE_MOUSE_CAMERA_LOOKAHEAD
        // 相机中心 = 玩家 + 鼠标 look-ahead 偏移，再按指数阻尼平滑趋近。
        // 鼠标屏幕偏移归一化到 [-0.5, 0.5]（屏幕中心 = 0 → 相机锁玩家）
        // 注：SFML 3 的 Vector2f 不支持逐分量乘除，这里手动展开
        const sf::Vector2f mouseF(static_cast<float>(input.mousePixel.x),
                                  static_cast<float>(input.mousePixel.y));
        const sf::Vector2f norm((mouseF.x - winSizeF.x * 0.5f) / winSizeF.x,
                                (mouseF.y - winSizeF.y * 0.5f) / winSizeF.y);
        const sf::Vector2f playerPos = m_playerShip->getPosition();

        // 强度从设置读（关闭时 = 0 → 相机硬跟随玩家）
        const GameSettings& gs = GameSettings::getInstance();
        const float lookAhead = gs.cameraLookAheadEnabled()
                              ? gs.cameraLookAheadStrength() : 0.f;

        // ★ 只阻尼【偏移量】，绝不阻尼船体位置。
        //   曾把阻尼加在绝对中心上（m_camCenter ← 阻尼趋近 playerPos + 偏移）：一阶滞后的
        //   稳态误差 = v·CAM_DAMP_TAU，且方向恰好是速度方向 → 表现为“舰船朝世界速度方向
        //   漂移 / 相机对不准准星”。偏移量阻尼没有这个副作用（鼠标怎么动都是局部平滑）。
        const sf::Vector2f offsetTarget(norm.x * viewSize.x * lookAhead,
                                        norm.y * viewSize.y * lookAhead);
        const float k = 1.f - std::exp(-deltaTime / CAM_DAMP_TAU);   // 指数阻尼
        m_camOffset += (offsetTarget - m_camOffset) * k;

        m_gameView.setCenter(playerPos + m_camOffset);
#else
        // 默认：相机硬跟随玩家（无 look-ahead / 无阻尼）
        m_gameView.setCenter(m_playerShip->getPosition());
#endif
        m_gameView.setSize(viewSize);
        m_uiView.setSize(winSizeF);
        m_uiView.setCenter(winSizeF / 2.f);
        m_window->setView(m_gameView);
    }

    // ── ★ 新流程: 输入 → Cmd → 执行 → 物理 ──

    std::vector<UICommand> uiCmds = m_ui.getCommandQueue().drain();

    // ★ 鼠标世界坐标（本次用积分前的相机中心，仅供下方 setNukeAim 这类前置消费者；
    //   炮塔瞄准与绘制要用物理后的第二次换算，见 update 末段）
    m_mouseWorld = m_window->mapPixelToCoords(input.mousePixel, m_gameView);

    // 2. PlayerCmd 生成 ShipCommand
    ShipCommand playerCmd = m_playerCmd.build(input, uiCmds);

    // ★ FireControl：同步鼠标指向（鼠标制导核弹的驾束指向点）
    m_playerShip->fireControl().setNukeAim(m_mouseWorld);

    // ★ 锁定目标死亡 → 自动解锁
    {
        Body* locked = m_playerShip->fireControl().lockedShip();
        if (locked && locked->isDead()) {
            m_playerShip->fireControl().unlockShip();
        }
    }

    // 主炮瞄准: 玩家 = 火控开 + mode0(直指鼠标, 无预瞄)。
    // gun.fire(扣扳机) 已由 PlayerCmd.buildGunCmd 从 mouseLeft 填入。
    // ★ aimPos 不在此填: 此刻的 m_mouseWorld 由积分前的相机算出，与开火时的
    //   hullOrigin()(积分后) 差一整帧位移 → 见物理后的重算。
    playerCmd.gun.fireControl = true;
    playerCmd.gun.mode        = 0;

    // 3. 玩家: 存活 → 设状态→物理积分→开火; 死亡 → 残骸(停指令/开火, 仍跑物理→惯性漂移)
    std::vector<TelemetrySnapshot::Feedback> results;
    if (m_playerShip->isDead()) {
        m_playerShip->becomeWreck();                 // 玩家死亡 → 残骸 (ownerType -1)
        if (m_playerShip->m_thrustHandle != -1) {    // 尸体不再推进 → 停加力循环音
            SoundEffectPlayer::getInstance().stopLooped(m_playerShip->m_thrustHandle);
            m_playerShip->m_thrustHandle = -1;
        }
    }
    if (!m_playerShip->isWreck()) {
        results = m_playerShip->executeCommand(playerCmd, deltaTime);
    }
    m_playerShip->updatePhysics(deltaTime);          // 残骸也积分（内部已关掉执行部分）

    // ★ 物理后重算鼠标世界点：换算基准必须与本帧 render 的 setCenter 同源，
    //   否则 gun.aimPos 与绘制/准星不在同一坐标系。
    //   ★ 两者都是【积分后的船体位置 + 阻尼偏移】：偏移只影响视野的柔和平移，
    //   船体位置必须用最新值（否则 v·dt 的一帧位移会让炮管追不上鼠标）。
#ifdef ENABLE_MOUSE_CAMERA_LOOKAHEAD
    m_gameView.setCenter(m_playerShip->getPosition() + m_camOffset);
#else
    m_gameView.setCenter(m_playerShip->getPosition());
#endif
    m_mouseWorld = m_window->mapPixelToCoords(input.mousePixel, m_gameView);
    playerCmd.gun.aimPos = m_mouseWorld;

    if (!m_playerShip->isWreck()) {
        auto fireRes = m_playerShip->fireWeapons(
            playerCmd, deltaTime, m_bullets, m_missiles, m_bulletId);
        results.insert(results.end(), fireRes.begin(), fireRes.end());
    }

    // 4. 敌人: EnemyCmd → 设状态 → 物理积分 → 开火; 死亡(残骸) → 只积分(惯性漂移/自转)
    for (auto& enemy : m_enemies) {
        if (enemy.isDead()) {
            enemy.updatePhysics(deltaTime);   // 尾段=integrateFrame, 无推力/控制力矩
            continue;
        }

        enemy.setParticles(&m_particles);
        enemy.setExhaustRenderer(&m_simpleExhaust);

        // ── 敌 AI：EnemyCmd 生成指令 → 推进/旋转/开火（自主交战）──
        m_enemyCmd.bindCapabilities(enemy.getCapabilities());
        TelemetrySnapshot selfSnap = enemy.snapshot();
        ShipCommand enemyCmd = m_enemyCmd.build(
            selfSnap,
            m_playerShip->getPosition(),
            m_playerShip->getVelocity(),
            deltaTime,
            enemy.enemyNavParams);

        enemy.executeCommand(enemyCmd, deltaTime);
        enemy.updatePhysics(deltaTime);
        enemy.fireWeapons(enemyCmd, deltaTime, m_bullets, m_missiles, m_bulletId);
    }

    // ★ 引擎限幅回读：将衰减后的 k 同步回 PlayerCmd
    m_playerCmd.syncAfterburner(m_playerShip->cmdAfterburner());

    // ── 弹道-甲片物理 (必须在弹丸 update 之前：射线从 pre-move 位置出发) ──
    // 只做编排：收集存活舰船装甲喂给物理核 SolidImpact；导弹近炸自决在核内触发。
    {
        std::vector<ArmorSystem*> enemyShips;
        for (auto& e : m_enemies)
            if (!e.isDead())
                enemyShips.push_back(&e.armor);
        std::vector<ArmorSystem*> playerShips;
        if (!m_playerShip->isDead())
            playerShips.push_back(&m_playerShip->armor);
        // ★ 残骸装甲（中立目标，owner −1）：双方弹丸/破片/核弹皆可命中——单独一路，
        //    不混入存活侧列表（避免核爆 allTargets 重复计数）。
        std::vector<ArmorSystem*> wreckShips;
        for (auto& e : m_enemies)
            if (e.isDead())
                wreckShips.push_back(&e.armor);
        if (m_playerShip->isDead())
            wreckShips.push_back(&m_playerShip->armor);

        solidImpact::World world{
            m_bullets,          // bullets
            m_fragments,        // fragments
            m_missiles,         // missiles
            enemyShips,         // enemyShipArmors
            playerShips,        // playerShipArmors
            wreckShips,         // wreckShipArmors
            m_bulletId,         // bulletId
            m_rng,              // rng
        };
        solidImpact::run(world, deltaTime);
    }

    // ── 船-船撞击 (冲量在物理积分后施加 → 下一帧生效的反冲) ──
    {
        // 收集帧内存活可碰撞舰体（含残骸）→ 物理模块只读遍历、对称施力。
        // 玩家/敌 = 有装甲系统者；残骸保留碰撞不再活动。
        std::vector<Body*> liveShips;
        liveShips.reserve(m_enemies.size() + 1);
        if (m_playerShip && m_playerShip->getArmorSystem())
            liveShips.push_back(m_playerShip.get());
        for (auto& e : m_enemies)
            if (e.getArmorSystem())
                liveShips.push_back(&e);
        resolveShipShipCollisions(liveShips, deltaTime);
    }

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
    m_playerBox.update(m_playerShip->getPosition(), m_playerShip->getVelocity());

    // ── 核弹手动引爆（空格）：在当前位置空爆己方驾束核弹 ──
    if (m_playerShip->consumeDetonateNuke()) {
        detonateBeamNukes();
    }

    // ── 尾焰（残骸引擎已死 → 跳过，防幽灵功率继续烧蚀/遮挡）──
    m_exhaustOccluders.clear();
    if (!m_playerShip->isWreck()) {
        const auto& t = m_playerShip->m_propulsion.getTelemetry();
        float thrustForce = t.massFlowRate * t.exhaustVelocity;
        float jetPower    = 0.5f * thrustForce * t.exhaustVelocity;

        // 发散角 tan 由 JetExhaust 缓存，经 getTanO/getTanH 复用（不在此重算）
        sf::Vector2f nPos, backDir;
        if (m_playerShip->plumeNozzle(nPos, backDir)) {   // 敌舰装甲伤害（无 Nozzle → 无尾焰伤害）
            std::vector<ArmorSystem*> eArmors;
            std::vector<sf::Vector2f> eVelocities;
            for (auto& e : m_enemies) {
                // 全体（存活 + 残骸）：尾焰烧蚀与弹丸同规则，对自己阵营无效，
                // 对敌活舰与残骸(−1)都有效。活舰自身不会进此列表。
                eArmors.push_back(&e.armor);
                eVelocities.push_back(e.getVelocity());
            }
            // ★ 非己方导弹（敌方弹）：与甲片损伤同一套逻辑 —— ProcessExhaust 逐甲片热剥蚀，
            //   烧穿 FragileBreachThreshold(5%) → Missile::isDead() 自然失效，无需额外接线。
            //   己方导弹免疫自己的尾焰；目标列表语义与 solidImpact::run / detonateBeamNukes 一致。
            for (auto& m : m_missiles) {
                if (m.isDead() || m.ownerType == 0) continue;
                eArmors.push_back(&m.getArmor());
                eVelocities.push_back(m.getVelocity());
            }
            exhaust::applyArmorDamage(eArmors, eVelocities,
                                      nPos, backDir,
                                      m_playerShip->m_propulsion.getTanO(),
                                      m_playerShip->m_propulsion.getTanH(),
                                      jetPower, &m_particles, deltaTime);
        }

        m_impingement.update(*m_playerShip, m_enemies, jetPower, thrustForce,
                             m_playerShip->m_propulsion.getTanO(),
                             m_playerShip->m_propulsion.getTanH());

        // 尾焰遮挡(阴影): 由烧蚀数据(enemyCenter + sigma)重建遮挡列表
        for (const auto& d : m_impingement.data())
            m_exhaustOccluders.push_back(ExhaustOccluder{d.enemyCenter, d.sigma_enemy});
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
    // 存活敌舰数（残骸不计）：判定器只吃快照，故在此补写。
    // cleanupDeadEntities 已在上方跑完，此处死亡舰已标 isDead。
    snap.aliveEnemies = 0;
    for (const ShipEnemy& e : m_enemies) {
        if (!e.isDead()) ++snap.aliveEnemies;
    }
    // 锁定状态：直接取火控当前锁的那个。死目标不会残留在这里 ——
    // cleanupDeadEntities 已在上方把锁定清成 nullptr（敌舰转残骸时同步解锁），
    // 故此处无需再判 isDead()。
    snap.hasLockTarget = (m_playerShip->fireControl().lockedShip() != nullptr);
    m_ui.update(deltaTime, snap);

    // ── 关卡推进（并行双轨 + 结束判定）──
    // 放在 snap 之后：判定器只吃这一份快照，不再额外 snapshot() 一次。
    const bool levelDone = m_levelDirector.update(snap);

    // ── 本局结束：关卡条件达成【或】玩家阵亡，先到先算 ──
    // ★ 玩家阵亡不是一条 endCond（CondType 里没有表达它的类型），故在此补一路。
    //   玩家死后成为残骸但装甲几何完整保留 → captureLevelResult 照采无误。
    // ★ 玩家阵亡即任务失败（结算规则）：只要这一帧玩家是死的，就判败 ——
    //   同帧互毁（也刚好全灭敌舰）也算败，关卡条件不翻盘。
    const bool playerDown = m_playerShip->isDead();
    if (!m_endTriggered && (levelDone || playerDown)) {
        m_endTriggered = true;
        m_playerLost   = playerDown;
        captureLevelResult();
        m_endDelay_s = kEndFreezeDelay_s;   // 余韵：世界再正常跑 1s 才定格
    }

    // ── 用时累计 ──
    // 走模拟 dt（已被 Game cap 在 0.1s），与物理推进同源，不用真实帧时间 m_fpsClock。
    // 暂停期间 StateMachine 只更新栈顶状态（PausedState 压栈）→ 本函数不被调用 → 不计。
    // 结束帧起停止累计：之后世界仍在演，但结算数据已冻结。
    if (!m_endTriggered)
        m_elapsed_s += deltaTime;

    // ── 定格倒计时 ──
    // 到点那一刻才生成结算文字（一局只生成一次，之后 m_worldFrozen 恒真）。
    if (m_endDelay_s > 0.f) {
        m_endDelay_s -= deltaTime;
        if (m_endDelay_s <= 0.f) {
            m_endDelay_s  = 0.f;
            m_worldFrozen = true;
            // 结算面板：构建斜切布局并触发飞入（数据已在定格前采好）
            if (m_window) m_endPanel.layoutForWindow(*m_window);
            m_endPanel.show(m_levelResult, m_playerLost);
        }
    }
}

// ============================================================
// captureLevelResult — 终局采样（一局一次，之后冻结）
// ============================================================

void PlayingState::captureLevelResult() {
    m_levelResult.levelId   = m_levelId;
    m_levelResult.elapsed_s = m_elapsed_s;

    // ── 玩家一方（1 艘）──
    // 玩家死了也照采：becomeWreck 只把 ownerType 改成 −1，装甲几何完整保留。
    if (m_playerShip)
        m_levelResult.player =
            Levels::sampleSide(m_playerShip->armor, m_playerShip->hardware());

    // ── 敌方一方（多艘累加）──
    // cleanupDeadEntities 已把死舰转残骸（不 erase），故此处遍历到的含残骸；
    // 残骸的总甲片数即"敌军原有总数"，被打掉的部分记为不存活 —— 正是要的口径。
    for (const ShipEnemy& e : m_enemies)
        Levels::accumulate(m_levelResult.enemy,
                           Levels::sampleSide(e.armor, e.hardware()));
}

// ============================================================
// detonateBeamNukes — 空格引爆己方驾束核弹（当前位置空爆）
// ============================================================

void PlayingState::detonateBeamNukes() {
    // 构建全目标装甲列表（玩家 + 敌舰 + 残骸 + 双方导弹）
    std::vector<ArmorSystem*> targets;
    if (m_playerShip)
        targets.push_back(&m_playerShip->armor);   // 含玩家残骸(死) → 核弹也能炸自己的残骸
    for (auto& e : m_enemies)
        targets.push_back(&e.armor);               // 含敌残骸(死)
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


// ============================================================
// cleanupDeadEntities
// ============================================================

void PlayingState::cleanupDeadEntities() {
    m_bullets.erase(std::remove_if(m_bullets.begin(), m_bullets.end(),
        [](const Bullet& b) { return !b.active; }), m_bullets.end());

    m_fragments.erase(std::remove_if(m_fragments.begin(), m_fragments.end(),
        [](const Bullet& f) { return !f.active; }), m_fragments.end());

    // ── 敌舰：死亡 → 残骸(永久保留, 不再活动, 仅渲染+碰撞) ──
    for (auto it = m_enemies.begin(); it != m_enemies.end(); ++it) {
        if (it->isDead() && !it->isWreck()) {
            // 清除指向该敌舰的导弹目标
            for (auto& m : m_missiles) {
                if (m.m_target == &(*it)) m.m_target = nullptr;
            }
            // 清除 FireControl 锁定目标
            if (m_playerShip && m_playerShip->fireControl().lockedShip() == &(*it)) {
                m_playerShip->fireControl().unlockShip();
            }
            it->becomeWreck();   // 敌死亡 → 永久残骸(不 erase)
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
#ifdef ENABLE_MOUSE_CAMERA_LOOKAHEAD
    // ★ 相机在绘制前重新对齐到【舰船最新位置 + 阻尼后的 look-ahead 偏移】。
    //   必须在此重设：update 里算偏移用的是物理积分【之前】的位置，不重设就会
    //   固定滞后 v·dt（高速下表现为画面抖动）。这正是原先的时序修正。
    //   注意顺序：只阻尼偏移量，船体位置用最新值硬对齐 —— 否则一阶滞后会
    //   产生 v·CAM_DAMP_TAU 的稳态偏移（方向 = 速度方向）。
    m_gameView.setCenter(m_playerShip->getPosition() + m_camOffset);
    window.setView(m_gameView);
#else
    // ★ 相机在物理更新后、绘制前对准舰船当前位置（消除"相机滞后一帧"导致的
    //   高速度画面抖动）：update 在物理后已用同源位置设过一次（供鼠标换算/炮塔瞄准），
    //   此处再设一次以吸收两者之间的位移（碰撞解算）——正常情况下与后者相等。
    m_gameView.setCenter(m_playerShip->getPosition());
    window.setView(m_gameView);
#endif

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

    if (!m_playerShip->isWreck())
        m_playerShip->m_propulsion.drawExhaust(window);  // 玩家尾焰（引擎内部渲染器）置于船体之上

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
        if (enemy.isWreck()) {
            // 残骸(中立, 已死)：白方框替代敌红菱形; 死亡舰不可锁定 → 无锁标
            m_debrisBox.update(enemy.getPosition(), enemy.getVelocity(), &enemy);
            m_debrisBox.draw(window, m_currentZoom, *m_playerShip, m_mouseWorld);
            continue;
        }
        m_enemyAimBox.update(enemy.getPosition(), enemy.getVelocity(), &enemy);
        if (m_playerShip->fireControl().lockedShip() == &enemy)
            m_enemyAimBox.drawLockMarker(window, m_currentZoom);
        m_enemyAimBox.draw(window, m_currentZoom, *m_playerShip, m_mouseWorld);
    }
    for (auto& m : m_missiles) {
        if (m.ownerType == 1) {
            m_enemyMissileAimBox.update(m.getPosition(), m.getVelocity());
            m_enemyMissileAimBox.draw(window, m_currentZoom, *m_playerShip, m_mouseWorld);
        } else {
            m_playerMissileBox.update(m.getPosition(), m.getVelocity());
            m_playerMissileBox.draw(window, m_currentZoom, *m_playerShip, m_mouseWorld);
        }
    }
    m_playerBox.draw(window, m_currentZoom, *m_playerShip, m_mouseWorld);
    // ★ 自绘准星不在此处画：本层早于 UI / 结算面板，在此绘制会被面板盖住。
    //   准星统一在本函数末尾（UI 之后）绘制。

    // ── 关卡目标空域（∟ 角标矩形 + 不随缩放的 ↓ 箭头）──
    // 只有带区域参数的条件（MoveTo / OutOfArea）才画得出；其余步骤类型无区域。
    // 已结束 → currentStep() 返回 nullptr → 自然不画。
    if (const Levels::Condition* step = m_levelDirector.currentStep()) {
        if (step->type == Levels::CondType::MoveTo ||
            step->type == Levels::CondType::OutOfArea) {
            m_levelTargetBox.setRegion(step->point, step->size);
            m_levelTargetBox.draw(window, m_currentZoom, *m_playerShip, m_mouseWorld);
        }
    }

    // ══ RenderLayer::Bloom — 批量光晕（additive，最后叠加）══
    for (const auto& bullet : m_bullets)
        bullet.addBloom(m_bloom);
    for (const auto& frag : m_fragments)
        frag.addBloom(m_bloom);
    m_bloom.drawBatched(window);
    m_bloom.clear();

    // ══ RenderLayer::ParticleGlow — 粒子 VFX 光晕层（世界最前端，bloom 之上）══
    //   单批次 additive 光晕（1 个 draw call，几何走持久顶点缓冲）。
    //   ★ 粒子尺寸是【屏幕像素】语义：成本与 zoom 解耦，放大画面不会再让覆盖
    //     面积按 1/zoom² 爆炸 —— 这是该层唯一的真实成本项（fill）。详见 effects.cpp。
    m_particles.draw(window);

    // ══ RenderLayer::UI ══
    // ★ 与 PausedState::render 同一逻辑：UI view 按【当前】窗口尺寸重建后再用，
    //   不依赖 update 里缓存的值 —— 定格时 update 早退，缓存可能是旧尺寸，
    //   而旧尺寸的 view 铺满新窗口会把 UI/结算面板整体拉伸。
    {
        const sf::Vector2u ws = window.getSize();
        const sf::Vector2f winSizeF(static_cast<float>(ws.x), static_cast<float>(ws.y));
        m_uiView.setSize(winSizeF);
        m_uiView.setCenter(winSizeF * 0.5f);
    }
    window.setView(m_uiView);
    m_ui.render(window);

    // ── 关卡文字（步骤提示 / 结束提示）──
    // uiView 是窗口像素空间，故直接用窗口尺寸定位。
    if (m_window) {
        const sf::Vector2f winSize(static_cast<float>(m_window->getSize().x),
                                   static_cast<float>(m_window->getSize().y));
        if (m_worldFrozen) {
            // 结算面板：右下大斜切 + 分层文字，飞入动画由 update 推进。
            // ★ 门控是 m_worldFrozen 而不是 finished()：结束后先留 kEndFreezeDelay_s
            //   的余韵（世界照跑、面板不出现），到点才定格显示。
            m_endPanel.layoutForWindow(*m_window);   // 保证窗口尺寸正确
            m_endPanel.render(window);
        } else if (const Levels::Condition* step = m_levelDirector.currentStep()) {
            // 教学步骤：只画"当前那一步"的文字。该步完成 → 指针前移 → 自动换成下一步。
            // 全部完成时指针已越界（currentStep 返回 nullptr），且此时必然已 finished。
            m_levelStepText.setText(step->text);
            m_levelStepText.setCentered(sf::Vector2f(winSize.x * 0.5f, kStepTextY));
            m_levelStepText.draw(window);
        }
    }

    // ── 自绘准星（OS 光标已隐藏）：全场景最上层 ──
    // ★ 必须在 UI / 关卡结算面板之后绘制：指针是交互主体，不能被面板盖住。
    //   改用 uiView（窗口像素空间）绘制 → 准星恒为屏幕固定尺寸，且一定盖在
    //   结算面板（同为屏幕坐标）之上。
    window.setView(m_uiView);
    m_mouseCrosshair.drawAt(window, 1.f);

    // ── 核爆白屏：比准星还高一层（连指针一起盖住）──
    //   峰值 = 一次反比(1 km→128，0 km→255)，0.5 s 内 (1−u)² 归零；见 ScreenFlash.h。
    //   view 仍是上面的 m_uiView（窗口像素空间），所以直接铺满整窗即可。
    if (const float flashA = ScreenFlash::getInstance().alpha(); flashA > 0.5f) {
        const sf::Vector2u ws = window.getSize();
        m_flashRect.setSize({static_cast<float>(ws.x), static_cast<float>(ws.y)});
        m_flashRect.setPosition({0.f, 0.f});
        m_flashRect.setFillColor(
            sf::Color(255, 255, 255, static_cast<std::uint8_t>(flashA)));
        window.draw(m_flashRect);
    }
}
