#include "PlayingRenderer.h"
#include "Camera.h"
#include "ScreenFlash.h"
#include "FireControl.h"          // ★ 临时任务：敌方导弹瞄准框的处置配色数据源
#include "../levels/LevelSession.h"

namespace {

// 教学步骤提示的纵向位置（UI 视图像素空间，y 自顶向下；顶部居中，避开 HUD 面板）
constexpr float kStepTextY = 90.f;

// ★ 临时任务：把【玩家火控】的处置结论折算成瞄准框配色档位。
//   优先级：近防炮当前目标 > 已派拦截弹 > 近防炮候选 > 仅在威胁名单 > 不在名单。
//   ★ 现在是每枚弹一次线性查（O(威胁数 × 来袭弹数)）；未来应换 O(1) 查表或一次收集。
ThreatMark enemyMissileMark(const FireControl& fc, const Missile& m) {
    const SensorTrack* tr = fc.trackFor(m.getId());
    if (!tr)                                return ThreatMark::None;
    if (tr->ciwsTarget)                     return ThreatMark::CiwsTarget;
    if (fc.interceptorCount(m.getId()) > 0) return ThreatMark::Intercepted;
    if (tr->ciwsCandidate)                  return ThreatMark::CiwsCandidate;
    return ThreatMark::Tracked;
}

}  // namespace

// ============================================================
// draw — 顶层：世界空间画完 → 切 UI 视图画覆盖层
// ============================================================
// 两段分属不同坐标系（世界 view 随 zoom 缩放 / uiView = 窗口像素），
// 中间那次 setView 是不可跨越的分界。

void PlayingRenderer::draw(sf::RenderWindow& window, Camera& camera,
                           BattleWorld& world,
                           const Levels::LevelSession& level,
                           const RenderSystems& fx) {
    drawWorldLayers(window, camera, world, level, fx);
    drawOverlay(window, camera, level, fx);
}

// ============================================================
// drawWorldLayers — 世界空间（相机 view）
// ============================================================

void PlayingRenderer::drawWorldLayers(sf::RenderWindow& window, Camera& camera,
                                      BattleWorld& world,
                                      const Levels::LevelSession& level,
                                      const RenderSystems& fx) {
    // ★ 视图对准已在物理阶段开头做过一次（Camera::update）。位姿推进在 render 之后，
    //   故本帧画面与物理读的是同一份状态 —— 不需要“绘制前再对准一次”。
    window.setView(camera.worldView());

    // ══ RenderLayer::ShipBody — 船体（不透明填充+甲带），在玩法元素背面 ══
    world.player->draw(window);                      // 玩家船（尾焰已拆出，见 WorldEffect）

    m_enemyAimBox.beginHitFrame();
    for (auto& enemy : world.enemies) {
        enemy.draw(window);
        m_enemyAimBox.update(enemy.getPosition(), enemy.getVelocity(), &enemy);
        // ★ 这一步产出的是【输入数据】而不是绘制 —— 但它依赖此刻的窗口 view
        //   （mapCoordsToPixel 走 window 当前视图），所以只能在这里做。
        m_enemyAimBox.feedHitTarget(
            sf::Vector2f(window.mapCoordsToPixel(enemy.getPosition())));
    }

    // ══ RenderLayer::WorldEffect — 爆炸/粒子/尾焰/导弹（船体之上）══
    // ★ 弹丸/破片本体不在此逐弹 draw（1 万弹 = 1 万次 draw call）；
    //   它们唯一的可见形态是下方 Bloom 层的批量曳光。
    if (!world.player->isWreck())
        world.player->m_propulsion.drawExhaust(window);  // 玩家尾焰（引擎内部渲染器）置于船体之上

    fx.impingement.draw(window);
    fx.impingement.clear();

    fx.exhaust.drawBatch(window);
    fx.exhaust.clear();

    for (const auto& m : world.missiles) {           // 导弹本体（瞄准框绘制在 Targeting 层）
        m.draw(window);
    }

    // ══ RenderLayer::Targeting — 瞄准框/锁定标记/己方位置/准星（世界最上层）══
    // ★ AimBox::draw 用单目标 targetPos/targetVel（update 设置，非命中缓存），
    //   因此每帧绘制前必须重设目标，否则所有框会叠在最后遍历的敌人/导弹上。
    for (auto& enemy : world.enemies) {
        if (enemy.isWreck()) {
            // 残骸(中立, 已死)：白方框替代敌红菱形; 死亡舰不可锁定 → 无锁标
            m_debrisBox.update(enemy.getPosition(), enemy.getVelocity(), &enemy);
            m_debrisBox.draw(window, camera.zoom(), *world.player, fx.mouseWorld);
            continue;
        }
        m_enemyAimBox.update(enemy.getPosition(), enemy.getVelocity(), &enemy);
        if (world.player->fireControl().lockedShip() == &enemy)
            m_enemyAimBox.drawLockMarker(window, camera.zoom());
        m_enemyAimBox.draw(window, camera.zoom(), *world.player, fx.mouseWorld);
    }
    // ★ 临时任务：敌方来袭弹的处置配色，数据源 = 玩家火控（只读查询）
    const FireControl& fc = world.player->fireControl();

    // ★ 不叠色：黄(None)/青(Intercepted)两组敌弹框先各自画进离屏 RT（max 混合 →
    //   同色重叠不叠 alpha），再整体贴回；其余档位与玩家导弹照旧直接画。
    const sf::View worldView   = camera.worldView();
    const sf::Vector2u winSize = window.getSize();
    if (m_aimTex.getSize() != winSize) (void)m_aimTex.resize(winSize);

    auto drawGroupNoStack = [&](ThreatMark want) {
        m_aimTex.clear(sf::Color::Transparent);
        m_aimTex.setView(worldView);
        m_enemyMissileAimBox.setNoStackBlend(true);
        for (const auto& m : world.missiles) {
            if (m.ownerType != 1) continue;
            if (enemyMissileMark(fc, m) != want) continue;
            m_enemyMissileAimBox.setThreatMark(want);
            m_enemyMissileAimBox.update(m.getPosition(), m.getVelocity());
            m_enemyMissileAimBox.draw(m_aimTex, camera.zoom(), *world.player, fx.mouseWorld);
        }
        m_enemyMissileAimBox.setNoStackBlend(false);
        m_aimTex.display();
        // 贴回：RT 与窗口同尺寸，用 1:1 像素视图铺满，贴完还原世界视图
        window.setView(sf::View(sf::FloatRect({0.f, 0.f}, sf::Vector2f(winSize))));
        window.draw(sf::Sprite(m_aimTex.getTexture()));
        window.setView(worldView);
    };
    drawGroupNoStack(ThreatMark::None);
    drawGroupNoStack(ThreatMark::Intercepted);

    for (const auto& m : world.missiles) {
        if (m.ownerType == 1) {
            const ThreatMark mk = enemyMissileMark(fc, m);   // ★ 临时任务
            if (mk == ThreatMark::None || mk == ThreatMark::Intercepted)
                continue;                                    // 已在上方离屏 RT 画过
            m_enemyMissileAimBox.setThreatMark(mk);
            m_enemyMissileAimBox.update(m.getPosition(), m.getVelocity());
            m_enemyMissileAimBox.draw(window, camera.zoom(), *world.player, fx.mouseWorld);
        } else {
            m_playerMissileBox.update(m.getPosition(), m.getVelocity());
            m_playerMissileBox.draw(window, camera.zoom(), *world.player, fx.mouseWorld);
        }
    }
    // 自身位置指示器：取本帧渲染用的那份船体位姿（位姿推进在 render 之后，故与船体同基准）
    m_playerBox.update(world.player->getPosition(), world.player->getVelocity());
    m_playerBox.draw(window, camera.zoom(), *world.player, fx.mouseWorld);
    // ★ 自绘准星不在此处画：本层早于 UI / 结算面板，在此绘制会被面板盖住。
    //   准星统一在本函数末尾（UI 之后）绘制。

    // ── 关卡目标空域（∟ 角标矩形 + 不随缩放的 ↓ 箭头）──
    // 只有带区域参数的条件（MoveTo / OutOfArea）才画得出；其余步骤类型无区域。
    // 已结束 → currentStep() 返回 nullptr → 自然不画。
    if (const Levels::Condition* step = level.currentStep()) {
        if (step->type == Levels::CondType::MoveTo ||
            step->type == Levels::CondType::OutOfArea) {
            m_levelTargetBox.setRegion(step->point, step->size);
            m_levelTargetBox.draw(window, camera.zoom(), *world.player, fx.mouseWorld);
        }
    }

    // ══ RenderLayer::Bloom — 批量光晕（additive，最后叠加）══
    for (const auto& bullet : world.bullets)
        bullet.addBloom(fx.bloom);
    for (const auto& frag : world.fragments)
        frag.addBloom(fx.bloom);
    fx.bloom.drawBatched(window);
    fx.bloom.clear();

    // ══ RenderLayer::ParticleGlow — 粒子 VFX 光晕层（世界最前端，bloom 之上）══
    // ★ 粒子尺寸是【屏幕像素】语义：成本与 zoom 解耦，放大画面不会让覆盖面积按
    //   1/zoom² 爆炸 —— 这是该层唯一的真实成本项（fill）。详见 effects.cpp。
    fx.particles.draw(window);
}

// ============================================================
// drawOverlay — 屏幕空间（uiView，坐标 = 窗口像素，不缩放的 HUD 层）
// ============================================================

void PlayingRenderer::drawOverlay(sf::RenderWindow& window, Camera& camera,
                                  const Levels::LevelSession& level,
                                  const RenderSystems& fx) {
    // ══ RenderLayer::UI ══
    // ★ UI view 按【当前】窗口尺寸重建后再用，不依赖 update 里缓存的值 —— 定格时
    //   update 早退，缓存可能是旧尺寸，旧 view 铺满新窗口会把 UI/面板整体拉伸。
    camera.syncUiView(window.getSize());
    window.setView(camera.uiView());
    fx.ui.render(window);

    drawLevelOverlay(window, level, fx);

    // ── 自绘准星（OS 光标已隐藏）：全场景最上层 ──
    // ★ 必须在 UI/结算面板之后画，指针是交互主体、不能被面板盖住。走 uiView
    //   （窗口像素空间）→ 准星恒为屏幕固定尺寸，且必然盖在同为屏幕坐标的面板之上。
    window.setView(camera.uiView());
    m_mouseCrosshair.drawAt(window, 1.f);

    // ── 核爆白屏：比准星还高一层（连指针一起盖住）──
    //   峰值一次反比(1 km→128，0 km→255)，0.5 s 内 (1−u)² 归零；见 ScreenFlash.h。
    if (const float flashA = ScreenFlash::getInstance().alpha(); flashA > 0.5f) {
        const sf::Vector2u ws = window.getSize();
        m_flashRect.setSize({static_cast<float>(ws.x), static_cast<float>(ws.y)});
        m_flashRect.setPosition({0.f, 0.f});
        m_flashRect.setFillColor(
            sf::Color(255, 255, 255, static_cast<std::uint8_t>(flashA)));
        window.draw(m_flashRect);
    }
}

// ============================================================
// drawLevelOverlay — 关卡表现：结算面板 / 教学步骤文字
// ============================================================
// 两者互斥：定格后只画结算面板，未定格只画当前那一步的文字。
// uiView 是窗口像素空间，故直接用窗口尺寸定位。

void PlayingRenderer::drawLevelOverlay(sf::RenderWindow& window,
                                       const Levels::LevelSession& level,
                                       const RenderSystems& fx) {
    const sf::Vector2f winSize(static_cast<float>(window.getSize().x),
                               static_cast<float>(window.getSize().y));

    if (level.frozen()) {
        // ★ 门控是 frozen() 而不是"已结束"：结束后先留余韵（世界照跑、面板不出现），
        //   到点才定格显示。飞入动画由 update 推进。
        fx.endPanel.layoutForWindow(window);
        fx.endPanel.render(window);
        return;
    }

    // 教学步骤：只画当前那一步。该步完成 → 指针前移 → 自动换成下一步。
    // 全部走完时 currentStep() 返回 nullptr，此时必然已结束。
    if (const Levels::Condition* step = level.currentStep()) {
        fx.stepText.setText(step->text);
        fx.stepText.setCentered(sf::Vector2f(winSize.x * 0.5f, kStepTextY));
        fx.stepText.draw(window);
    }
}
