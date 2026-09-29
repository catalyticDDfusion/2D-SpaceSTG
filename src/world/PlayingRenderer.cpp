#include "PlayingRenderer.h"
#include "Camera.h"
#include "ScreenFlash.h"
#include "FireControl.h"          // ★ 临时任务：敌方导弹瞄准框的处置配色数据源
#include "../core/Body.h"                 // 右侧读数：读锁定目标的位姿/速度（Body 接口）
#include "../core/Constants.h"            // Const::PI（小地图圆缘角度盘）
#include "../ui/outputFormat.h"            // numFormat（小地图比例尺数值）
#include "../levels/LevelSession.h"
#include "../ui/layout/DefaultLayout.h"   // MinimapLayout / DamagePreviewLayout（HUD 常量与配色）
#include "../system/armor/ArmorSystem.h"   // 损伤示意图：读甲片本地几何
#include <SFML/System/Angle.hpp>          // sf::radians（小地图速度线段旋转）
#include <cmath>                          // std::hypot / std::atan2（小地图量程与方位）
#include <algorithm>                      // std::min / std::max（损伤示意图包围盒）
#include <limits>                         // std::numeric_limits（读数"无解"用 inf）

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
    drawOverlay(window, camera, world, level, fx);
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
    // 预测刹车：终点角 = 指向 + ω符号 × brakeDist；扇形张开 = min(|ω| × 1s, brakeDist)。
    //   （算法本体：ShipPlayer::brakeDistDeg —— ω²/(2α)，α 取 1 s 滑窗实测最大值）
    constexpr float kSweepHorizonSec = 1.f;
    constexpr float kSweepMaxDeg     = 359.5f;   // 张开角封顶 <360°：绕回一圈会在自身上重叠
    constexpr float kBrakeMaxDeg     = 720.f;    // 刹车角距超过两周 → 视为"过大"，走 1s 兜底
    const float wSign = (fx.snap.angularVelocity > 0.f) ? 1.f
                      : (fx.snap.angularVelocity < 0.f) ? -1.f : 0.f;
    const float wAbs  = (fx.snap.angularVelocity >= 0.f) ? fx.snap.angularVelocity
                                                         : -fx.snap.angularVelocity;
    const float swept = wAbs * kSweepHorizonSec;
    // 刹车角距可用？ 哨兵 -1（测不到 α / 数值炸了）与 > 两周 一律视为【过大】。
    const float brakeDist   = fx.snap.brakeDist_deg;
    const bool  brakeUsable = (brakeDist > 0.f && brakeDist <= kBrakeMaxDeg);
    // 张开角 = min(|ω| × 1s, 刹车角距)；【过大】时不被 brakeDist 截断，直接用 1s 兜底。
    const float rawSweep = (brakeUsable && brakeDist < swept) ? brakeDist : swept;
    const float sweep    = (rawSweep < kSweepMaxDeg) ? rawSweep : kSweepMaxDeg;
    const float endAngle = brakeUsable ? (fx.snap.angle + wSign * brakeDist) : fx.snap.angle;
    m_playerBox.setBrake(wSign * sweep, endAngle, brakeUsable && (swept < brakeDist));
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
                                  BattleWorld& world,
                                  const Levels::LevelSession& level,
                                  const RenderSystems& fx) {
    // ══ RenderLayer::UI ══
    // ★ UI view 按【当前】窗口尺寸重建后再用，不依赖 update 里缓存的值 —— 定格时
    //   update 早退，缓存可能是旧尺寸，旧 view 铺满新窗口会把 UI/面板整体拉伸。
    camera.syncUiView(window.getSize());
    window.setView(camera.uiView());
    fx.ui.render(window);

    // 小地图：HUD 之上、准星之下（准星要压在一切之上）。走 uiView = 窗口像素空间。
    drawMinimap(window, world, camera.zoom());

    // 小地图【右侧】的遥测读数（独立模块，见 drawReadout）。
    drawReadout(window, world, fx.snap);

    drawLevelOverlay(window, level, fx);

    // 右下角损伤示意图：与主视图同渲染器、不同意图（全套换色、不压暗）。
    // ★ 画完留在【预览视图】上，紧接着的 setView(uiView) 负责还原（准星要 uiView）。
    drawDamagePreview(window, world);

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
// drawMinimap — 正下方圆形小地图：我方恒在圆心，其余按相对位置/相对速度
// ============================================================
// ★ 取数：直接读 BattleWorld 的实体（getPosition/getVelocity），不经 TelemetrySnapshot。
//   理由：本类本来就持有 world 的引用、且已被约定"不得写入世界"，不必为此动跨层契约。
// ★ 频率：每帧全量重扫（enemies + missiles），无采样、无节流 —— 量程依赖 camera.zoom()，
//   滚轮一动就得跟着变，任何节流都会让尺度滞后。
// ★ 不遍历 bullets：炮弹数量最大且无信息量（破片更甚），是唯一有量级成本的一张表。

void PlayingRenderer::drawMinimap(sf::RenderWindow& window,
                                  const BattleWorld& world, float cameraZoom) {
    using namespace MinimapLayout;   // 函数内 using：避免文件级引入 R 这类短名

    if (!world.player) return;

    const sf::Vector2f winSize(static_cast<float>(window.getSize().x),
                               static_cast<float>(window.getSize().y));
    if (winSize.x <= 0.f || winSize.y <= 0.f) return;

    // 圆心：左下竖滑条组右侧、贴下缘（x 由 MinimapLayout::CX 锚定，不再水平居中）
    const sf::Vector2f c(CX, winSize.y - BOTTOM_MARGIN - R);
    // 量程 = 主视图可见【半对角线】× 系数（滚轮缩放时同步）
    const float viewHalfDiag =
        0.5f * std::hypot(winSize.x * cameraZoom, winSize.y * cameraZoom);
    const float rangeM = viewHalfDiag * MINIMAP_RANGE_FACTOR;   // 小地图量程（世界单位）

    // ── 1) 圆缘（只描边，不填充）──
    m_minimapCircle.setRadius(R);
    m_minimapCircle.setOrigin({R, R});
    m_minimapCircle.setPosition(c);
    m_minimapCircle.setFillColor(BG);   // CRT 绿底（低 alpha）
    m_minimapCircle.setOutlineThickness(BORDER_THICK);
    m_minimapCircle.setOutlineColor(BORDER);
    window.draw(m_minimapCircle);

    const sf::Vector2f selfPos = world.player->getPosition();
    const sf::Vector2f selfVel = world.player->getVelocity();
    const float lim = R - EDGE_PAD;

    // ── 1b) 比例尺：等距同心环 + 最内环数值 ──
    //     ① 环在【像素】上等距；② 间距对应一个 1-2-5-10 世界距离的阶梯值，缩放时按阶梯【跳变】；
    //     ③ 步长：自最细档往上找，取【第一个"能塞下的环数 ≤ SCALE_MAX_RINGS"】的档
    //       ⇒ 环数尽量多、绝不超上限；★ 超标是【换更粗一档尺度】的信号，不是拒绝绘制第 N+1 环。
    //     ★ 只标【最内环】的数值（方位 = 东偏南 SCALE_LABEL_DEG）。
    {
        // 1-2-5-10 阶梯（世界米）：idx → 1,2,5,10,20,50,…（每十进制 1/2/5）
        auto ladderWorld = [](int idx) -> double {
            const double base = std::pow(10.0, idx / 3);
            const int    m    = idx % 3;                 // 0→1, 1→2, 2→5
            return base * (m == 0 ? 1.0 : (m == 1 ? 2.0 : 5.0));
        };
        // 世界距离 → 像素半径：与 toMap 同一映射。★ 不钳位 —— 超量程的环该【不画】
        //（toMap 的"贴圆缘"是标记专用，照抄会让超量程的环叠在圆缘上且令下面的 break 永不生效）。
        auto pxRadius = [&](double worldM) {
            return static_cast<float>(lim * std::sqrt(worldM / static_cast<double>(rangeM)));
        };

        // 环数：该步长下"能塞进圆内"的环数（与绘制同一判据，边界不会不一致）
        auto ringsFor = [&](float px) {
            int c = 0;
            for (int k = 1; k <= SCALE_MAX_RINGS + 1; ++k) {
                if (px * static_cast<float>(k) > lim) break;
                ++c;
            }
            return c;   // 返回 SCALE_MAX_RINGS+1 即"超标"→ 得换更粗的一档
        };

        // 步长：自最细档往上找，取【第一个"环数 ≤ 上限"】的档（= 环数尽量多，不超上限）。
        // ★ 超标是【换下一档尺度】的信号，**不是**拒绝绘制第 N+1 个环。
        int stepIdx = 0;
        for (int i = 0; i < 40; ++i) {
            if (ringsFor(pxRadius(ladderWorld(i))) <= SCALE_MAX_RINGS) { stepIdx = i; break; }
        }
        const double stepWorld = ladderWorld(stepIdx);
        const float  stepPx    = pxRadius(stepWorld);

        // 把该步长下塞得下的环全部画出（数量已由步长保证 ≤ 上限，不再截断）
        for (int k = 1; ; ++k) {
            const float r = stepPx * static_cast<float>(k);   // 像素等距
            if (r > lim) break;
            m_minimapRing.setRadius(r);
            m_minimapRing.setOrigin({r, r});
            m_minimapRing.setPosition(c);
            m_minimapRing.setFillColor(sf::Color::Transparent);
            m_minimapRing.setOutlineThickness(RING_THICK);
            m_minimapRing.setOutlineColor(RING);
            window.draw(m_minimapRing);
        }

        // 最内环的数值：固定标在【东偏南 SCALE_LABEL_DEG】
        const float a = SCALE_LABEL_DEG * (Const::PI / 180.f);
        m_minimapScaleText.setText(
            outputFormat::numFormat(stepWorld, "m", outputFormat::Style::Prefix, 4));
        m_minimapScaleText.setCharacterSize(SCALE_TEXT_SIZE);
        m_minimapScaleText.setColor(RING_TEXT);
        m_minimapScaleText.setCentered({c.x + std::cos(a) * stepPx, c.y + std::sin(a) * stepPx});
        m_minimapScaleText.draw(window);
    }

    // ── 1c) 十字准线：贯穿圆心的水平/垂直基准线（同一条旋转 90° 复用）──
    {
        m_minimapCross.setSize({R * 2.f, CROSS_THICK});
        m_minimapCross.setOrigin({R, CROSS_THICK * 0.5f});   // 左中点 = 圆心 ⇒ 旋转绕圆心、不偏心
        m_minimapCross.setPosition(c);
        m_minimapCross.setFillColor(CROSS);
        m_minimapCross.setRotation(sf::radians(0.f));
        window.draw(m_minimapCross);
        m_minimapCross.setRotation(sf::radians(Const::PI / 2.f));
        window.draw(m_minimapCross);
    }

    // 世界 → 小地图屏幕偏移：径向【开根】，超出量程贴圆缘（保留方位）
    //   |结果| = lim × sqrt(min(dist / rangeM, 1))
    auto toMap = [&](const sf::Vector2f& worldPos) {
        const sf::Vector2f rel = worldPos - selfPos;
        const float dist = rel.length();
        if (dist <= 0.f) return sf::Vector2f{0.f, 0.f};
        float t = dist / rangeM;
        if (t > 1.f) t = 1.f;                       // 超出量程 → 贴圆缘
        return rel / dist * (lim * std::sqrt(t));
    };

    // 实心菱形（舰船 / 自己 / 残骸）
    auto drawDiamond = [&](const sf::Vector2f& at, const sf::Color& col) {
        const float h = SHIP_DIA * 0.5f;
        m_minimapDiamond.setPointCount(4);
        m_minimapDiamond.setPoint(0, {0.f, -h});
        m_minimapDiamond.setPoint(1, {h, 0.f});
        m_minimapDiamond.setPoint(2, {0.f, h});
        m_minimapDiamond.setPoint(3, {-h, 0.f});
        m_minimapDiamond.setPosition(at);
        m_minimapDiamond.setFillColor(col);
        window.draw(m_minimapDiamond);
    };

    // 实心三角（导弹）：顶点朝上，对齐 enemyMissileAimBox 的顶点朝上约定
    auto drawTriangle = [&](const sf::Vector2f& at, const sf::Color& col) {
        const float h = MISSILE_SIZE * 0.5f;
        m_minimapTriangle.setPointCount(3);
        m_minimapTriangle.setPoint(0, {0.f, -h * 1.15f});
        m_minimapTriangle.setPoint(1, {h, h * 0.6f});
        m_minimapTriangle.setPoint(2, {-h, h * 0.6f});
        m_minimapTriangle.setPosition(at);
        m_minimapTriangle.setFillColor(col);
        window.draw(m_minimapTriangle);
    };

    // 相对速度线段（无箭头）：从标记中心沿 |v_rel| 方向伸出，【颜色与所属标记一致】。
    // ★ 长度不随缩放变：用自己的 m/s→px 尺度（开根 + 封顶），与位置映射无关。
    auto drawRelVel = [&](const sf::Vector2f& at, const sf::Vector2f& vRel,
                          const sf::Color& col) {
        const float relSpeed = vRel.length();
        if (relSpeed < VEL_DEADZONE_MPS) return;   // 基本静止 → 不画线（标记照画）
        float t = relSpeed / VEL_FULL_MPS;
        if (t > 1.f) t = 1.f;
        const float len = VEL_MAX_PX * std::sqrt(t);
        if (len <= 0.f) return;
        const sf::Vector2f u = vRel / relSpeed;      // 单位方向
        m_minimapVelLine.setSize({len, VEL_LINE_THICK});
        m_minimapVelLine.setOrigin({0.f, VEL_LINE_THICK * 0.5f});   // 左中：绕起点伸出
        // ★ 从标记【外缘】起画：低速时线段只有几个像素，从中心起会被标记盖光
        m_minimapVelLine.setPosition(at + u * VEL_START_PX);
        m_minimapVelLine.setRotation(sf::radians(std::atan2(u.y, u.x)));
        m_minimapVelLine.setFillColor(col);
        window.draw(m_minimapVelLine);
    };

    // ── 2) 舰船：敌舰（红菱形）/ 残骸（白菱形）。两者都给相对速度线段 ──
    //    ★ 残骸也标 —— 对齐主视图的 debrisBox（白菱形 = 可继续击毁的中立目标）。
    //    线段先画、标记后画，使线从标记底下伸出。
    for (const ShipEnemy& e : world.enemies) {
        const sf::Vector2f d   = toMap(e.getPosition());
        const sf::Color    col = e.isWreck() ? WRECK_COLOR : ENEMY_COLOR;
        drawRelVel(c + d, e.getVelocity() - selfVel, col);
        drawDiamond(c + d, col);
    }

    // ── 3) 导弹：敌方黄 / 我方绿（三角）；线段【只给玩家威胁名单里的敌弹】 ──
    //    威胁判定走 FireControl::trackFor（稳定接口；nullptr = 不在名单），
    //    不走临时任务那套 ThreatMark（它自己标了"未来要删"）。
    const FireControl& fc = world.player->fireControl();
    for (const Missile& m : world.missiles) {
        if (m.isDead()) continue;
        const sf::Vector2f d = toMap(m.getPosition());
        const bool      enemy = (m.ownerType == 1);     // 约定：1 = 敌，0 = 玩家
        const sf::Color col   = enemy ? MISSILE_ENEMY : MISSILE_ALLY;
        if (enemy && fc.trackFor(m.getId()))            // 在威胁名单里 → 给线段
            drawRelVel(c + d, m.getVelocity() - selfVel, col);
        drawTriangle(c + d, col);
    }

    // ── 4) 自己：恒在圆心，最后画 → 永远压在最上层 ──
    drawDiamond(c, SELF_COLOR);
}

// ============================================================
// drawReadout — 小地图【右侧】的遥测读数（独立模块：直接 TextRender 到屏幕）
// ============================================================
// ★ 与小地图分开：这里的数据一半来自遥测快照（本舰加速度 / 引擎功率），一半来自
//   火控的【锁定目标】（距离 / 相对速度 / 连线正交分解 / 最近点）；小地图一个都不用，
//   小地图也不该反过来依赖这里的取数。两者只是【坐标挨着】。
// ★ 无锁定目标 → 目标那 6 行整段不画（不是画成 inf）：没有目标就没有"目标参数"可言。
//   其余无解才显示 inf：最近点【已过去】（时间） / 相对静止（时间） / 连线退化为零向量。

void PlayingRenderer::drawReadout(sf::RenderWindow& window,
                                  const BattleWorld& world,
                                  const TelemetrySnapshot& snap) {
    using namespace ReadoutLayout;
    if (!world.player) return;

    const sf::Vector2u ws = window.getSize();
    if (ws.x == 0u || ws.y == 0u) return;

    constexpr float kInf = std::numeric_limits<float>::infinity();

    // ── 本舰 ──
    //   加速度：快照存的是 g（ShipPlayer 里 /9.8f），此处换回 m/s²。
    //   引擎实际功率 = ½·T·Ve（喷射功率，同 PhysicsStep 喂给尾焰/伤害锥的 jetPower）。
    const float accel_mps2 = snap.accel_gees * 9.8f;
    const float power_W    = 0.5f * snap.thrust_N * snap.exhaustVel_mps;

    // ── 锁定目标：连线(LOS)正交分解 ──
    //   r = 目标 − 玩家（连线）；u = r/|r|；v_rel = 目标速度 − 玩家速度
    //   接近速度 = −(v_rel·u)   （正 = 在接近，负 = 在拉开）
    //   水平速度 = v_rel 垂直于连线的分量模长（恒 ≥ 0，与接近/拉开无关）
    //   最近点：t = −(r·v_rel)/|v_rel|²；d = |r + v_rel·t|（垂直距离）
    //   ★ t ≤ 0 ⇒ 最近点【已经过去】⇒ 按当前速度永远到不了 ⇒ 时间无解 = inf
    //     （原来夹到 0 是错的：那等于谎称“最近点就是现在”）。
    //   d 用【未夹】的 t 算 ⇒ 无论最近点在将来还是过去，它都是同一个几何量
    //     （两轨迹最近能靠多近），恒有解；它回答的不是“能不能到”，而是“能靠多近”。
    //   ★ 相对静止（|v_rel| ≈ 0）：距离恒定 → d 就是当前距离（有解），t 无解 → inf。
    float dist_m = kInf, vrel_mps = kInf, closing_mps = kInf;
    float lateral_mps = kInf, tCpa_s = kInf, dCpa_m = kInf;

    // ★ 没锁定目标就【不显示目标参数】：本舰那 2 行照画，目标那 6 行整段不出。
    const Body* tgt = world.player->fireControl().lockedShip();
    if (tgt) {
        const sf::Vector2f r  = tgt->getPosition() - world.player->getPosition();
        const sf::Vector2f vr = tgt->getVelocity() - world.player->getVelocity();
        const auto dot = [](const sf::Vector2f& a, const sf::Vector2f& b) {
            return a.x * b.x + a.y * b.y;
        };
        dist_m   = std::hypot(r.x, r.y);
        vrel_mps = std::hypot(vr.x, vr.y);

        if (dist_m > 1e-3f) {                       // 连线为零向量时 u 无定义 → 保持 inf
            const sf::Vector2f u = r / dist_m;
            const float along = dot(vr, u);          // 沿连线分量（> 0 = 沿连线远离）
            closing_mps = -along;
            lateral_mps = std::sqrt(std::max(vrel_mps * vrel_mps - along * along, 0.f));
        }
        if (vrel_mps > 1e-3f) {
            const float tRaw = -dot(r, vr) / (vrel_mps * vrel_mps);
            if (tRaw > 0.f) tCpa_s = tRaw;          // t ≤ 0（已过去）→ 保持 inf = 无解
            // 垂距：对【任意】tRaw 都成立（最近点在过/将来都是同一个几何量）
            dCpa_m = std::hypot(r.x + vr.x * tRaw, r.y + vr.y * tRaw);
        } else {
            dCpa_m = dist_m;                         // 相对静止：距离恒定 ⇒ 最近点距离 = 当前距离
        }
    }

    // 无解 → 只显示 inf，★ 不拼单位（单位已由行标签说明；numFormat 会给 inf 也拼上单位，
    // 那样会印出 "infm"）。
    const auto fmt = [](float v, const char* unit, outputFormat::Style st) {
        if (!std::isfinite(v)) return std::string("inf");
        return outputFormat::numFormat(v, unit, st);
    };
    const std::string values[ROW_COUNT] = {
        fmt(accel_mps2,  "m/s²", outputFormat::Style::Prefix),
        fmt(power_W,     "W",    outputFormat::Style::Prefix),
        fmt(dist_m,      "m",    outputFormat::Style::Prefix),
        fmt(vrel_mps,    "m/s",  outputFormat::Style::Prefix),
        fmt(closing_mps, "m/s",  outputFormat::Style::Prefix),
        fmt(lateral_mps, "m/s",  outputFormat::Style::Prefix),
        fmt(tCpa_s,      "s",    outputFormat::Style::Prefix),
        fmt(dCpa_m,      "m",    outputFormat::Style::Prefix),
    };

    // 首行上缘 = 小地图圆上缘（圆下缘 − 2R）；左缘 = 圆心 + 半径 + GAP_X。
    const float x    = MinimapLayout::CX + MinimapLayout::R + GAP_X;
    const float yTop = static_cast<float>(ws.y) - MinimapLayout::BOTTOM_MARGIN
                     - 2.f * MinimapLayout::R;
    const float xVal = x + LABEL_W;
    const int   rows = tgt ? ROW_COUNT : ROW_SELF;

    for (int i = 0; i < rows; ++i) {
        const float cy = yTop + ROW_H * (static_cast<float>(i) + 0.5f);
        ReadoutRow& row = m_readout[i];

        // 字号/颜色/静态标签只写一次 —— 否则每帧 setCharacterSize 会把字形标记为待重整形
        if (!row.init) {
            row.label.setCharacterSize(FONT);
            row.value.setCharacterSize(FONT);
            row.label.setColor(LABEL);
            row.value.setColor(VALUE);
            row.label.setText(LABELS[i]);
            row.init = true;
        }

        row.label.setLeftCentered({x, cy});
        row.label.draw(window);
        row.value.setText(values[i]);
        row.value.setLeftCentered({xVal, cy});
        row.value.draw(window);
    }
}

// ============================================================
// drawDamagePreview — 右下角护甲/模块损伤示意图
// ============================================================
// ★ 与主视图【同一个渲染器】，只是换意图：ShipRenderStyle::DamageSchematic
//   （甲带 绿-黄-红 / 模块与炮管 绿-红；不压暗、不混烧灼；背景体积填充照旧）。
//   为什么不再自己写一套配色：换色点散在四层里，维护两份必然走偏。
// ★ 视图【只平移、不旋转】：船保持自身朝向 → 看到的就是船真实的样子。
//   视图绕中心转会画出圆弧 —— 枢轴不是几何中心，转起来就是"晃"。
// ★ 跨度取【本地包围盒对角线】× LOCAL_FIT：本地量旋转无关 ⇒ 转起来不"呼吸"；
//   且任意朝向都塞得下。方形面板 + 方形视图 ⇒ 不拉伸。
// ★ 无背板、无边框：直接叠在场景上。画完【留在预览视图上】，由调用方还原 uiView。
// ★ 取数直接读 world 的装甲（同小地图），不经 TelemetrySnapshot —— ArmorSystem 不在契约里。

void PlayingRenderer::drawDamagePreview(sf::RenderWindow& window,
                                        const BattleWorld& world) {
    using namespace DamagePreviewLayout;
    if (!world.player) return;

    const ArmorSystem& armor = *world.player->getArmorSystem();
    const auto& plates = armor.GetPlates();
    if (plates.empty()) return;

    // ── 本地包围盒（旋转无关）──
    sf::Vector2f lo(1e30f, 1e30f), hi(-1e30f, -1e30f);
    auto grow = [&](const sf::Vector2f& v) {
        lo.x = std::min(lo.x, v.x); lo.y = std::min(lo.y, v.y);
        hi.x = std::max(hi.x, v.x); hi.y = std::max(hi.y, v.y);
    };
    for (const auto& p : plates) { grow(p.localA); grow(p.localB); }

    const float diag = std::hypot(hi.x - lo.x, hi.y - lo.y);
    if (!(diag > 0.f)) return;

    // ── 面板矩形（窗口像素）──
    const sf::Vector2u ws = window.getSize();
    const float left = static_cast<float>(ws.x) - RIGHT_MARGIN - PANEL;
    const float top  = static_cast<float>(ws.y) - BOTTOM_MARGIN - PANEL;
    if (left < 0.f || top < 0.f) return;   // 窗口太小 → 干脆不画，免得糊到别的面板上

    // ── 损坏模块列表：底缘贴预览上缘，逐行【向上】生长 ──
    //   格式：模块名【左对齐】、状态词【右对齐】，两端分贴面板的左右缘。
    //   ★ 只列已【摧毁】的 —— ModuleHealth::DAMAGED 全工程从未被写入，没有"受伤"这一档。
    //   ★ 摧毁 = 功能失能，不等于"甲打烂了"：阈值按模块类型分档（反应堆仅 5%），
    //     所以这里会列出外观仍完好的模块 —— 列表说"功能没了"，预览说"甲还有多厚"。
    for (int i = 0, row = 0; i < armor.GetModuleCount(); ++i) {
        if (!armor.IsModuleDestroyed(i)) continue;   // 只关心坏掉的
        const ModuleDef* def = armor.GetModuleDef(i);
        if (!def) continue;                          // 越界返回 nullptr（API 契约）

        const float cy = top - LIST_GAP - ROW_H * (static_cast<float>(row) + 0.5f);
        if (cy < 0.f) break;                         // 顶出窗口就停，不画半行

        // 两端同色（警示红）：这一行整个都在报"这个模块没了"，名称不必再分主次
        m_dmgName.setCharacterSize(FONT);
        m_dmgName.setColor(HUDLayout::TEXT_DANGER);
        m_dmgName.setText(def->name);
        m_dmgName.setLeftCentered({left, cy});       // 左缘贴面板左缘
        m_dmgName.draw(window);

        m_dmgState.setCharacterSize(FONT);
        m_dmgState.setColor(HUDLayout::TEXT_DANGER);
        m_dmgState.setText("损坏");
        // 右对齐 = 左端起在 (右缘 − 实测字宽)；宽度不给猜的列宽，字形一变就错
        m_dmgState.setLeftCentered(
            {left + PANEL - m_dmgState.getLocalBounds().size.x, cy});
        m_dmgState.draw(window);

        ++row;
    }

    // ── 舰船：自建方形视图 + viewport 钉在面板矩形上 ──
    //   中心取本地包围盒中心的【世界坐标】⇒ 该点恒落面板中心；不设旋转 ⇒ 船原样。
    //   pxPerMeter 由 ShipRenderer 从视图推算 = PANEL / 跨度 ⇒ 甲带宽度自动跟着放大。
    sf::View pv;
    pv.setSize({diag * LOCAL_FIT, diag * LOCAL_FIT});
    pv.setCenter(armor.LocalToWorld((lo + hi) * 0.5f));
    pv.setViewport(sf::FloatRect({left / static_cast<float>(ws.x),
                                  top  / static_cast<float>(ws.y)},
                                 {PANEL / static_cast<float>(ws.x),
                                  PANEL / static_cast<float>(ws.y)}));
    window.setView(pv);
    world.player->draw(window, ShipRenderStyle::DamageSchematic);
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
