#include "PlayingRenderer.h"
#include "Camera.h"
#include "ShipRenderer.h"
#include "core/ScreenFlash.h"
#include "FireControl.h"
#include "../core/Body.h"                 // 右侧读数：读锁定目标的位姿/速度（Body 接口）
#include "../core/Constants.h"            // Const::PI（小地图中心十字旋转）
#include "../ui/outputFormat.h"            // numFormat（小地图比例尺数值）
#include "../ui/UiTheme.h"                  // 角标 / 发丝线（HUD 边框语言）
#include "../levels/LevelSession.h"
#include "../ui/layout/DefaultLayout.h"   // MinimapLayout / DamagePreviewLayout（HUD 常量与配色）
#include "../system/armor/ArmorSystem.h"   // 损伤示意图：读甲片本地几何
#include "../core/Palette.h"              // 配色真源
#include <SFML/System/Angle.hpp>          // sf::radians（小地图速度线段旋转）
#include <SFML/System/Clock.hpp>          // sf::Clock（小地图单击/双击计时）
#include <SFML/Window/Mouse.hpp>          // sf::Mouse（读数区悬浮展开）
#include <cmath>                          // std::hypot / std::atan2（小地图量程与方位）
#include <chrono>                         // 覆盖层分段计时（诊断用）
#include <algorithm>                      // std::min / std::max（损伤示意图包围盒）
#include <limits>                         // std::numeric_limits（读数"无解"用 inf）
#include <unordered_set>                  // 导弹分组：loose/已入组 id 去重
#include <unordered_map>                  // 导弹分组：id → alive 下标

namespace {

// ── 反舰弹分组阈值（位置为屏幕像素；★ Camera::zoom = 米/像素 → 米 = px × zoom）──
constexpr float kGroupXYThreshPx = 80.f;    // 位置并入阈值（屏幕像素）
constexpr float kGroupVelThresh  = 120.f;   // 速度并入阈值（m/s）
constexpr float kGroupBoxMargin  = 1.1f;    // 组框范围余量
constexpr float kGroupBoxMinPx    = 18.f;    // 组框最小边（屏幕像素）
constexpr float kGroupBoxMaxPx    = 150.f;   // 组框最大边（屏幕像素）
constexpr float kGroupEvictMargin = 1.25f;   // 剔除阈值 = 并入阈值 × 此值（滞回，抑制闪烁）
constexpr float kGroupZoomRebuildEps = 0.002f;  // zoom 增长超过此比例 → 判定为“拉远”并重建
constexpr float kGroupBoxHideZoom = 1.f;    // zoom < 此值（拉近）→ 单枚已可分辨：不画组框

// ── 导弹本体（临时模型）：白色三角，与装甲的三角甲片【同形同尺寸】，全部硬编码。
//   ★ 本地坐标与装甲一致（见 Missile 构造的 AddHullPlate）：y 轴朝后，
//     弹尖 = (0, -HalfLen)、弹底两角 = (±HalfW, +HalfLen)；交模型变换时旋转角 = angle + 90°。
//   ★ 不读弹种参数（各型弹长/弹宽不同，这里统一成默认型）；将来换美术资源时整段替换。
constexpr float kMissileTriHalfLen = 1.0f;   // 弹尖到弹底中点 (m)：默认弹长 2 m 的一半
constexpr float kMissileTriHalfW   = 0.1f;   // 弹底半宽 (m)：默认弹宽 0.2 m 的一半

// 分段计时：steady_clock 时间差 → 毫秒（世界层的三段：本体 / 瞄准框 / 尾焰）
float msBetween(std::chrono::steady_clock::time_point a,
                std::chrono::steady_clock::time_point b) {
    return std::chrono::duration<float, std::milli>(b - a).count();
}

ThreatMark enemyMissileMark(const FireControl& fc, const Missile& m) {
    const SensorTrack* tr = fc.trackFor(m.getId());
    if (!tr)                                return ThreatMark::None;
    if (tr->ciwsTarget)                     return ThreatMark::CiwsTarget;
    if (fc.interceptorCount(m.getId()) > 0) return ThreatMark::Intercepted;
    if (tr->ciwsCandidate)                  return ThreatMark::CiwsCandidate;
    return ThreatMark::Tracked;
}

}  // namespace


void PlayingRenderer::draw(sf::RenderWindow& window, Camera& camera,
                           BattleWorld& world,
                           const Levels::LevelSession& level,
                           const RenderSystems& fx, bool showUi,
                           bool showBulletLines) {
    drawWorldLayers(window, camera, world, level, fx, showBulletLines);   // 含 aimbox
    if (showUi) {
        drawOverlay(window, camera, world, level, fx);
    } else {
        // ★ F2 关掉整块 UI：只留帧率（对比 UI 绘制开销需要同一套读数）
        camera.syncUiView(window.getSize());
        window.setView(camera.uiView());
        fx.ui.renderFps(window);
    }
}

// ============================================================
// updateMissileGroups — 反舰弹 4D(x,y,vx,vy) 分组（增量：每帧清洗 ~1%）
// ============================================================
void PlayingRenderer::updateMissileGroups(const std::list<Missile>& missiles, float zoom) {
    if (zoom > m_lastGroupZoom * (1.f + kGroupZoomRebuildEps)) m_missileGroups.clear();
    m_lastGroupZoom = zoom;
    struct Mv { unsigned long long id; sf::Vector2f pos, vel; };
    std::vector<Mv> alive;
    alive.reserve(missiles.size());
    for (const auto& m : missiles) {
        if (m.ownerType != 1 || m.isInterceptor()) continue;
        alive.push_back({ m.getId(), m.getPosition(), m.getVelocity() });
    }
    std::unordered_map<unsigned long long, int> look;
    look.reserve(alive.size() * 2);
    for (int i = 0; i < static_cast<int>(alive.size()); ++i) look[alive[i].id] = i;

    auto recompute = [&](MissileGroup& g) {
        g.sumX = g.sumY = g.sumVX = g.sumVY = 0.0;
        g.count = 0;
        g.minX = g.minY =  std::numeric_limits<float>::max();
        g.maxX = g.maxY = -std::numeric_limits<float>::max();
        for (auto id : g.ids) {
            const Mv& v = alive[look[id]];
            g.sumX += v.pos.x; g.sumY += v.pos.y;
            g.sumVX += v.vel.x; g.sumVY += v.vel.y;
            ++g.count;
            g.minX = std::min(g.minX, v.pos.x); g.maxX = std::max(g.maxX, v.pos.x);
            g.minY = std::min(g.minY, v.pos.y); g.maxY = std::max(g.maxY, v.pos.y);
        }
    };

    // 回落集合（被剔除的成员 + 未入组的新弹），去重
    std::vector<unsigned long long> loose;
    std::unordered_set<unsigned long long> looseSet;
    auto addLoose = [&](unsigned long long id) {
        if (looseSet.insert(id).second) loose.push_back(id);
    };

    const float thXY     = kGroupXYThreshPx * zoom;             // 屏幕像素 → 米
    const float evictXY  = thXY * kGroupEvictMargin;            // 剔除阈值（滞回）
    const float evictVel = kGroupVelThresh * kGroupEvictMargin;

    for (auto& g : m_missileGroups) {
        g.ids.erase(std::remove_if(g.ids.begin(), g.ids.end(),
                     [&](unsigned long long id) { return look.find(id) == look.end(); }),
                    g.ids.end());
        if (g.ids.empty()) continue;
        recompute(g);
        if (g.count <= 1) continue;

        const float cx  = static_cast<float>(g.sumX  / g.count);
        const float cy  = static_cast<float>(g.sumY  / g.count);
        const float cvx = static_cast<float>(g.sumVX / g.count);
        const float cvy = static_cast<float>(g.sumVY / g.count);
        const size_t before = g.ids.size();
        g.ids.erase(std::remove_if(g.ids.begin(), g.ids.end(), [&](unsigned long long id) {
            const Mv& v = alive[look[id]];
            const bool out = std::abs(v.pos.x - cx) > evictXY ||
                             std::abs(v.pos.y - cy) > evictXY ||
                             std::abs(v.vel.x - cvx) > evictVel ||
                             std::abs(v.vel.y - cvy) > evictVel;
            if (out) addLoose(id);
            return out;
        }), g.ids.end());
        if (g.ids.size() != before && !g.ids.empty()) recompute(g);
    }
    m_missileGroups.erase(std::remove_if(m_missileGroups.begin(), m_missileGroups.end(),
                          [](const MissileGroup& g) { return g.ids.empty(); }),
                          m_missileGroups.end());

    std::unordered_set<unsigned long long> grouped;
    for (const auto& g : m_missileGroups)
        for (auto id : g.ids) grouped.insert(id);
    for (const auto& a : alive)
        if (!grouped.count(a.id)) addLoose(a.id);

    for (auto id : loose) {
        const Mv& v = alive[look[id]];
        int hit = -1;
        for (int gi = 0; gi < static_cast<int>(m_missileGroups.size()); ++gi) {
            const auto& g = m_missileGroups[gi];
            const float cx  = static_cast<float>(g.sumX  / g.count);
            const float cy  = static_cast<float>(g.sumY  / g.count);
            const float cvx = static_cast<float>(g.sumVX / g.count);
            const float cvy = static_cast<float>(g.sumVY / g.count);
            if (std::abs(v.pos.x - cx) > thXY || std::abs(v.pos.y - cy) > thXY) continue;
            if (std::abs(v.vel.x - cvx) > kGroupVelThresh ||
                std::abs(v.vel.y - cvy) > kGroupVelThresh) continue;
            hit = gi; break;
        }
        if (hit < 0) {
            MissileGroup g;
            g.ids.push_back(id);
            g.sumX = v.pos.x; g.sumY = v.pos.y;
            g.sumVX = v.vel.x; g.sumVY = v.vel.y;
            g.count = 1;
            g.minX = g.maxX = v.pos.x; g.minY = g.maxY = v.pos.y;
            m_missileGroups.push_back(std::move(g));
        } else {
            auto& g = m_missileGroups[hit];
            g.ids.push_back(id);
            g.sumX += v.pos.x; g.sumY += v.pos.y;
            g.sumVX += v.vel.x; g.sumVY += v.vel.y;
            ++g.count;
            g.minX = std::min(g.minX, v.pos.x); g.maxX = std::max(g.maxX, v.pos.x);
            g.minY = std::min(g.minY, v.pos.y); g.maxY = std::max(g.maxY, v.pos.y);
        }
    }
}


void PlayingRenderer::drawWorldLayers(sf::RenderWindow& window, Camera& camera,
                                      BattleWorld& world,
                                      const Levels::LevelSession& level,
                                      const RenderSystems& fx,
                                      bool showBulletLines) {
    window.setView(camera.worldView());

    world.player->draw(window);

    m_enemyAimBox.beginHitFrame();
    for (auto& enemy : world.enemies) {
        enemy.draw(window);
        m_enemyAimBox.update(enemy.getPosition(), enemy.getVelocity(), &enemy);
        m_enemyAimBox.feedHitTarget(
            sf::Vector2f(window.mapCoordsToPixel(enemy.getPosition())));
    }

    // ══ 玩法元素层 — 爆炸/粒子/尾焰/导弹（船体之上）══
    if (!world.player->isWreck())
        world.player->m_propulsion.drawExhaust(window);  // 玩家尾焰（引擎内部渲染器）置于船体之上

    fx.impingement.draw(window);
    fx.impingement.clear();

    const auto tExh0 = std::chrono::steady_clock::now();
    fx.exhaust.drawBatch(window);
    fx.exhaust.clear();
    m_worldMs[3] = msBetween(tExh0, std::chrono::steady_clock::now());   // 尾焰批次

    // ══ 导弹本体：白色三角（与装甲三角甲片同形同尺寸、同一套变换）══
    // ★ 全部导弹合进【一个】顶点数组、一帧一次 draw：枚数再多也只是顶点数线性增长，
    //   没有每枚的 VertexArray / 临时 vector / 装甲带重建（那是掉帧的根源）。
    {
        const auto tBody0 = std::chrono::steady_clock::now();
        const std::size_t n = world.missiles.size();
        if (n > 0) {
            sf::VertexArray& tris = m_missileBodyVerts;
            tris.clear();
            tris.resize(n * 3);
            std::size_t v = 0;
            for (const auto& m : world.missiles) {
                // 与 m_armor 完全相同的变换（ArmorSystem 的旋转角就是 angle + 90°）：
                // 本地 → 世界 = position + R(angle+90°) · local
                const float rad = (m.angle + 90.f) * Const::PI / 180.f;
                const float c   = std::cos(rad), s = std::sin(rad);
                const sf::Vector2f p = m.getPosition();
                auto local = [&](float lx, float ly) {
                    return sf::Vector2f(p.x + lx * c - ly * s,
                                        p.y + lx * s + ly * c);
                };
                tris[v++] = sf::Vertex{local(0.f, -kMissileTriHalfLen),             Palette::WHITE};
                tris[v++] = sf::Vertex{local(-kMissileTriHalfW, kMissileTriHalfLen), Palette::WHITE};
                tris[v++] = sf::Vertex{local( kMissileTriHalfW, kMissileTriHalfLen), Palette::WHITE};
            }
            window.draw(tris);
        }
        m_worldMs[0] = msBetween(tBody0, std::chrono::steady_clock::now());   // 导弹本体
    }

    // ══ 瞄准层 — 瞄准框/锁定标记/己方位置/准星（世界最上层）══
    // ★ AimBox::draw 用单目标 targetPos/targetVel（update 设置，非命中缓存），
    //   因此每帧绘制前必须重设目标，否则所有框会叠在最后遍历的敌人/导弹上。
    for (auto& enemy : world.enemies) {
        if (enemy.isWreck()) {
            m_debrisBox.update(enemy.getPosition(), enemy.getVelocity(), &enemy);
            m_debrisBox.draw(window, camera.zoom(), *world.player, fx.mouseWorld);
            continue;
        }
        m_enemyAimBox.update(enemy.getPosition(), enemy.getVelocity(), &enemy);
        if (world.player->fireControl().lockedShip() == &enemy)
            m_enemyAimBox.drawLockMarker(window, camera.zoom());
        m_enemyAimBox.draw(window, camera.zoom(), *world.player, fx.mouseWorld);
    }
    const FireControl& fc = world.player->fireControl();

    const float zoomNow = camera.zoom();
    const auto  tBox0   = std::chrono::steady_clock::now();
    updateMissileGroups(world.missiles, zoomNow);
    const bool groupBoxes = (zoomNow >= kGroupBoxHideZoom);
    for (const auto& g : m_missileGroups) {
        if (!groupBoxes || g.count < 2) continue;
        const float inv = 1.f / static_cast<float>(g.count);
        const sf::Vector2f c (static_cast<float>(g.sumX  * inv), static_cast<float>(g.sumY  * inv));
        const sf::Vector2f cv(static_cast<float>(g.sumVX * inv), static_cast<float>(g.sumVY * inv));
        // 范围 ×1.1，再夹到 [最小边, 最大边]（屏幕像素）；米 → px = 米 / zoom
        const float wpx = std::clamp((g.maxX - g.minX) * kGroupBoxMargin / zoomNow,
                                     kGroupBoxMinPx, kGroupBoxMaxPx);
        const float hpx = std::clamp((g.maxY - g.minY) * kGroupBoxMargin / zoomNow,
                                     kGroupBoxMinPx, kGroupBoxMaxPx);
        m_missileGroupBox.setHalfSize({ wpx * 0.5f * zoomNow, hpx * 0.5f * zoomNow });
        m_missileGroupBox.update(c, cv);
        m_missileGroupBox.draw(window, zoomNow, *world.player, fx.mouseWorld);
    }

    // 屏幕内不再画框（改拖尾），两趟"不叠色"离屏 RT 随之废弃。
    const sf::View worldView = camera.worldView();
    m_worldMs[1] = msBetween(tBox0, std::chrono::steady_clock::now());   // 分组框
    const auto tBoxDraw0 = std::chrono::steady_clock::now();

    // 导弹标记：屏幕内 = 1px 轨迹拖尾（整批一次 draw）；屏幕外 = 边缘方向标记。
    //   颜色：我方固定蓝；敌方按威胁状态（与原来的框同一套配色）。
    //   敌方框的"屏内"形式已废弃 —— 拖尾本身已表达位置/方向/速度。
    m_missileTrails.clear();
    const sf::Vector2f playerNow = world.player->getPosition();
    for (const auto& m : world.missiles) {
        const bool enemy = (m.ownerType == 1);
        const ThreatMark mk = enemy ? enemyMissileMark(fc, m) : ThreatMark::None;
        const sf::Color col = enemy ? threatMarkColor(mk)
                                    : Palette::alpha(Palette::ALLY_MISSILE, 200);
        m_enemyMissileAimBox.setThreatMark(mk);
        m_enemyMissileAimBox.setEdgeColor(col);
        m_enemyMissileAimBox.update(m.getPosition(), m.getVelocity());

        if (m_enemyMissileAimBox.isOffScreen(worldView, camera.zoom())) {
            m_enemyMissileAimBox.draw(window, camera.zoom(), *world.player, fx.mouseWorld);
        } else {
            missileTrailMark::appendTrail(m, m_missileTrails, col, playerNow);
        }
    }
    if (m_missileTrails.getVertexCount() > 0) {
        // ★ 拖尾顶点是玩家相对坐标 ⇒ 视图中心也减去玩家位置，两者相消，画面与绝对坐标一致。
        sf::View relView = worldView;
        relView.setCenter(worldView.getCenter() - playerNow);
        window.setView(relView);
        window.draw(m_missileTrails);
        window.setView(worldView);
    }
    m_worldMs[2] = msBetween(tBoxDraw0, std::chrono::steady_clock::now());   // 拖尾 + 屏外标记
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
    const float rawSweep = (brakeUsable && brakeDist < swept) ? brakeDist : swept;
    const float sweep    = (rawSweep < kSweepMaxDeg) ? rawSweep : kSweepMaxDeg;
    const float endAngle = brakeUsable ? (fx.snap.angle + wSign * brakeDist) : fx.snap.angle;
    m_playerBox.setBrake(wSign * sweep, endAngle, brakeUsable && (swept < brakeDist));
    m_playerBox.draw(window, camera.zoom(), *world.player, fx.mouseWorld);

    if (const Levels::Condition* step = level.currentStep()) {
        if (step->type == Levels::CondType::MoveTo ||
            step->type == Levels::CondType::OutOfArea) {
            m_levelTargetBox.setRegion(step->point, step->size);
            m_levelTargetBox.draw(window, camera.zoom(), *world.player, fx.mouseWorld);
        }
    }

    // ══ 泛光层 — 批量光晕（additive，最后叠加）══
    const sf::View bloomView = camera.worldView();
    const sf::FloatRect viewRect(bloomView.getCenter() - bloomView.getSize() * 0.5f,
                                 bloomView.getSize());
    for (const auto& bullet : world.bullets)
        bullet.addBloom(fx.bloom, viewRect);
    for (const auto& frag : world.fragments)
        frag.addBloom(fx.bloom, viewRect);
    fx.bloom.drawBatched(window);
    fx.bloom.clear();

    // Tab 按住：直接子弹的 1px 线叠加（独立于 Bloom；不走 fragments）
    if (showBulletLines) m_bulletLines.draw(window, world.bullets);

    // ══ 粒子光晕层 — 粒子 VFX 光晕（世界最前端，bloom 之上）══
    fx.particles.draw(window);
}


void PlayingRenderer::drawOverlay(sf::RenderWindow& window, Camera& camera,
                                  BattleWorld& world,
                                  const Levels::LevelSession& level,
                                  const RenderSystems& fx) {
    // ══ UI 层 ══
    // ★ UI view 按【当前】窗口尺寸重建后再用，不依赖 update 里缓存的值。
    camera.syncUiView(window.getSize());
    window.setView(camera.uiView());

    // ── 分段计时（诊断用）：UI / 地图 / 读数 / 关卡字 / 损伤图 / 准星+其余 ──
    auto tick = [] { return std::chrono::steady_clock::now(); };
    auto ms   = [](auto a, auto b) {
        return std::chrono::duration<float, std::milli>(b - a).count();
    };
    auto t0 = tick();

    fx.ui.render(window);
    auto t1 = tick();

    drawMinimap(window, world, camera.zoom());
    auto t2 = tick();

    drawReadout(window, world, fx.snap);
    auto t3 = tick();

    drawLevelOverlay(window, level, fx);
    auto t4 = tick();

    // 右下角损伤示意图：与主视图同渲染器、不同意图（全套换色、不压暗）。
    drawDamagePreview(window, world);
    auto t5 = tick();

    window.setView(camera.uiView());
    UiTheme::drawCornerMarks(window, 26.f, 24.f, UiTheme::paper(40), 1.f);

    // ── 自绘准星（OS 光标已隐藏）：全场景最上层 ──
    // ★ 必须在 UI/结算面板之后画，指针是交互主体、不能被面板盖住。
    window.setView(camera.uiView());
    m_mouseCrosshair.drawAt(window, 1.5f);

    // 准心左下角：主炮弹种/autoAIM/备弹比 + 反舰/拦截弹种与备弹比
    m_crosshairReadout.draw(window, fx.snap);

    // ── 核爆白屏：比准星还高一层（连指针一起盖住）──
    if (const float flashA = ScreenFlash::getInstance().alpha(); flashA > 0.5f) {
        const sf::Vector2u ws = window.getSize();
        m_flashRect.setSize({static_cast<float>(ws.x), static_cast<float>(ws.y)});
        m_flashRect.setPosition({0.f, 0.f});
        m_flashRect.setFillColor(
            Palette::alpha(Palette::WHITE, static_cast<std::uint8_t>(flashA)));
        window.draw(m_flashRect);
    }

    const auto t6 = tick();
    m_overlayMs[0] = ms(t0, t1);   // GameUI（面板/横条/终端 HUD/帧率）
    m_overlayMs[1] = ms(t1, t2);   // 小地图
    m_overlayMs[2] = ms(t2, t3);   // 遥测读数
    m_overlayMs[3] = ms(t3, t4);   // 关卡目标字
    m_overlayMs[4] = ms(t4, t5);   // 损伤示意图
    m_overlayMs[5] = ms(t5, t6);   // 角标 + 准星 + 准星读数 + 白屏
}

// ============================================================
// drawMinimap — 右上角方形小地图：我方恒在中心，其余按相对位置/相对速度
// ============================================================
// ★ 不遍历 bullets：炮弹数量最大且无信息量（破片更甚），是唯一有量级成本的一张表。

void PlayingRenderer::drawMinimap(sf::RenderWindow& window,
                                  const BattleWorld& world, float cameraZoom) {
    using namespace MinimapLayout;

    if (!world.player) return;

    const sf::Vector2f winSize(static_cast<float>(window.getSize().x),
                               static_cast<float>(window.getSize().y));
    if (winSize.x <= 0.f || winSize.y <= 0.f) return;

    const float curR = minimapRadius();
    const sf::Vector2f c = minimapCenter(winSize);

    // 目标量程：手动 = 主视图可见半对角线 × 系数（滚轮同步）；自动 = 兜住所有在役敌舰
    float target = 0.5f * std::hypot(winSize.x * cameraZoom, winSize.y * cameraZoom)
                 * MINIMAP_RANGE_FACTOR;
    if (m_minimapAuto) {
        const sf::Vector2f pl = world.player->getPosition();
        float far = 0.f;
        for (const ShipEnemy& e : world.enemies)
            if (!e.isWreck()) far = std::max(far, (e.getPosition() - pl).length());
        target = (far > 0.f) ? far : m_minimapRangeM;   // 无在役敌舰 → 保持当前量程
    }
    if (m_minimapRangeM <= 0.f)        m_minimapRangeM = target;
    else if (m_minimapRangeM < target) m_minimapRangeM = std::min(m_minimapRangeM * AUTO_ZOOM_IN,  target);
    else if (m_minimapRangeM > target) m_minimapRangeM = std::max(m_minimapRangeM * AUTO_ZOOM_OUT, target);
    const float rangeM = m_minimapRangeM;

    // 命中缓存（同 aimBox：绘制时建立、输入时消费）
    m_minimapCenter = c;
    m_minimapR      = curR;

    m_minimapSquare.setSize({curR * 2.f, curR * 2.f});
    m_minimapSquare.setOrigin({curR, curR});
    m_minimapSquare.setPosition(c);
    m_minimapSquare.setFillColor(BG);   // CRT 绿底（低 alpha）
    window.draw(m_minimapSquare);

    const sf::Vector2f selfPos = world.player->getPosition();
    const sf::Vector2f selfVel = world.player->getVelocity();
    const float lim = curR - EDGE_PAD;

    // ── 1b) 比例尺：方形网格 + 第一条网格线数值 ──
    {
        // 1-2-5-10 阶梯（世界米）：idx → 1,2,5,10,20,50,…（每十进制 1/2/5）
        auto ladderWorld = [](int idx) -> double {
            const double base = std::pow(10.0, idx / 3);
            const int    m    = idx % 3;                 // 0→1, 1→2, 2→5
            return base * (m == 0 ? 1.0 : (m == 1 ? 2.0 : 5.0));
        };
        // 世界距离 → 像素半径：与 toMap 同一映射（不钳位；超量程的网格线不画）
        auto pxRadius = [&](double worldM) {
            return static_cast<float>(lim * std::sqrt(worldM / static_cast<double>(rangeM)));
        };

        // 每轴总格数 = 2×每半轴线数 + 2（中心线 + 最外框）
        auto cellsFor = [&](float px) {
            if (px <= 0.f) return 0;
            const int n = static_cast<int>(lim / px);
            return 2 * n + 2;
        };

        // 从最细档往上找：格数在 [MIN, MAX] 内的档；选中后画该档全部线（不截断）
        int stepIdx = -1;
        for (int i = 0; i < 40; ++i) {
            const int cells = cellsFor(pxRadius(ladderWorld(i)));
            if (cells >= SCALE_MIN_CELLS && cells <= SCALE_MAX_CELLS) { stepIdx = i; break; }
        }
        // 1-2-5 阶梯可能没有正好落在带内的档：取离带最近的档，而不是少画
        if (stepIdx < 0) {
            int best = 1000000;
            for (int i = 0; i < 40; ++i) {
                const int cells = cellsFor(pxRadius(ladderWorld(i)));
                const int d = (cells < SCALE_MIN_CELLS) ? (SCALE_MIN_CELLS - cells)
                            : (cells > SCALE_MAX_CELLS) ? (cells - SCALE_MAX_CELLS) : 0;
                if (d < best) { best = d; stepIdx = i; }
            }
        }
        if (stepIdx < 0) stepIdx = 0;
        const double stepWorld = ladderWorld(stepIdx);
        const float  stepPx    = pxRadius(stepWorld);

        m_minimapGridLine.setFillColor(RING);
        for (int k = 1; static_cast<float>(k) * stepPx <= lim + 0.001f; ++k) {
            const float off = stepPx * static_cast<float>(k);
            // 竖线（左右各一条）
            m_minimapGridLine.setSize({RING_THICK, curR * 2.f});
            m_minimapGridLine.setOrigin({RING_THICK * 0.5f, curR});
            m_minimapGridLine.setPosition({c.x + off, c.y});
            window.draw(m_minimapGridLine);
            m_minimapGridLine.setPosition({c.x - off, c.y});
            window.draw(m_minimapGridLine);
            // 横线（上下各一条）
            m_minimapGridLine.setSize({curR * 2.f, RING_THICK});
            m_minimapGridLine.setOrigin({curR, RING_THICK * 0.5f});
            m_minimapGridLine.setPosition({c.x, c.y + off});
            window.draw(m_minimapGridLine);
            m_minimapGridLine.setPosition({c.x, c.y - off});
            window.draw(m_minimapGridLine);
        }

        // 最外框
        m_minimapGridLine.setSize({RING_THICK, curR * 2.f});
        m_minimapGridLine.setOrigin({RING_THICK * 0.5f, curR});
        m_minimapGridLine.setPosition({c.x + curR, c.y});
        window.draw(m_minimapGridLine);
        m_minimapGridLine.setPosition({c.x - curR, c.y});
        window.draw(m_minimapGridLine);
        m_minimapGridLine.setSize({curR * 2.f, RING_THICK});
        m_minimapGridLine.setOrigin({curR, RING_THICK * 0.5f});
        m_minimapGridLine.setPosition({c.x, c.y + curR});
        window.draw(m_minimapGridLine);
        m_minimapGridLine.setPosition({c.x, c.y - curR});
        window.draw(m_minimapGridLine);

        // 第一条网格线的数值：标在 +x 轴第一条竖线旁
        m_minimapScaleText.setText(
            outputFormat::numFormat(stepWorld, "m", outputFormat::Style::Prefix, 4));
        m_minimapScaleText.setCharacterSize(SCALE_TEXT_SIZE);
        m_minimapScaleText.setColor(RING_TEXT);
        m_minimapScaleText.setCentered({c.x + stepPx, c.y - SCALE_TEXT_SIZE * 0.8f});
        m_minimapScaleText.draw(window);
    }

    {
        m_minimapCross.setSize({curR * 2.f, CROSS_THICK});
        m_minimapCross.setOrigin({curR, CROSS_THICK * 0.5f});   // 左中点 = 中心 ⇒ 旋转绕中心、不偏心
        m_minimapCross.setPosition(c);
        m_minimapCross.setFillColor(CROSS);
        m_minimapCross.setRotation(sf::radians(0.f));
        window.draw(m_minimapCross);
        m_minimapCross.setRotation(sf::radians(Const::PI / 2.f));
        window.draw(m_minimapCross);
    }

    // 世界 → 小地图屏幕偏移：径向【开根】，再按方框边 clamp（保方向）
    //   |结果| = lim × sqrt(dist / rangeM)，然后 max(|x|,|y|) ≤ lim
    auto toMap = [&](const sf::Vector2f& worldPos) {
        const sf::Vector2f rel = worldPos - selfPos;
        const float dist = rel.length();
        if (dist <= 0.f) return sf::Vector2f{0.f, 0.f};
        sf::Vector2f p = rel / dist * (lim * std::sqrt(dist / rangeM));
        const float m = std::max(std::abs(p.x), std::abs(p.y));
        if (m > lim) p *= lim / m;
        return p;
    };

    // ── 标记批次：本帧重建，顶点色一次性提交（逐枚 Shape + draw 在千枚级是瓶颈）──
    m_mmVelLines.clear();
    m_mmDiamonds.clear();
    m_mmMissiles.clear();

    auto pushTri = [](sf::VertexArray& va, sf::Vector2f a, sf::Vector2f b, sf::Vector2f d,
                      sf::Color col) {
        va.append(sf::Vertex{a, col});
        va.append(sf::Vertex{b, col});
        va.append(sf::Vertex{d, col});
    };
    auto pushQuad = [&](sf::VertexArray& va, sf::Vector2f a, sf::Vector2f b,
                        sf::Vector2f d, sf::Vector2f e, sf::Color col) {
        pushTri(va, a, b, d, col);
        pushTri(va, a, d, e, col);
    };

    // 实心菱形（舰船 / 残骸）：四顶点 → 两个三角
    auto pushDiamond = [&](const sf::Vector2f& at, const sf::Color& col, float scale = 1.f) {
        const float h = SHIP_DIA * 0.5f * scale;
        const sf::Vector2f p0{at.x, at.y - h}, p1{at.x + h, at.y};
        const sf::Vector2f p2{at.x, at.y + h}, p3{at.x - h, at.y};
        pushTri(m_mmDiamonds, p0, p1, p2, col);
        pushTri(m_mmDiamonds, p0, p2, p3, col);
    };

    // 实心三角（导弹）：顶点朝上，对齐 enemyMissileAimBox 的顶点朝上约定
    auto pushMissile = [&](const sf::Vector2f& at, const sf::Color& col) {
        const float h = MISSILE_SIZE * 0.5f;
        pushTri(m_mmMissiles,
                {at.x, at.y - h * 1.15f},
                {at.x + h, at.y + h * 0.6f},
                {at.x - h, at.y + h * 0.6f}, col);
    };

    // 相对速度线段（无箭头）：从标记外缘沿 |v_rel| 方向伸出，【颜色与所属标记一致】。
    // ★ 长度不随缩放变：用自己的 m/s→px 尺度（开根 + 封顶），与位置映射无关。
    auto pushRelVel = [&](const sf::Vector2f& at, const sf::Vector2f& vRel,
                          const sf::Color& col) {
        const float relSpeed = vRel.length();
        if (relSpeed < VEL_DEADZONE_MPS) return;   // 基本静止 → 不画线（标记照画）
        float t = relSpeed / VEL_FULL_MPS;
        if (t > 1.f) t = 1.f;
        const float len = VEL_MAX_PX * std::sqrt(t);
        if (len <= 0.f) return;
        const sf::Vector2f u = vRel / relSpeed;
        const sf::Vector2f a = at + u * VEL_START_PX;   // 起点在标记外缘
        const sf::Vector2f b = a + u * len;
        const sf::Vector2f n{-u.y * (VEL_LINE_THICK * 0.5f), u.x * (VEL_LINE_THICK * 0.5f)};
        pushQuad(m_mmVelLines, a - n, a + n, b + n, b - n, col);
    };

    // ── 2) 舰船：敌舰（红菱形）/ 残骸（白菱形）。两者都给相对速度线段 ──
    //    线段先入批、标记后入批 ⇒ 线从标记底下伸出。
    //    ★ 序号按 enemies 全表递增（含残骸）→ 调用方可直接映射回同一张表。
    m_minimapContacts.clear();
    const Body* locked = world.player->fireControl().lockedShip();
    int enemyIndex = 0;
    for (const ShipEnemy& e : world.enemies) {
        const int idx = enemyIndex++;
        const sf::Vector2f d   = toMap(e.getPosition());
        const sf::Color    col = e.isWreck() ? WRECK_COLOR : ENEMY_COLOR;
        pushRelVel(c + d, e.getVelocity() - selfVel, col);
        pushDiamond(c + d, col, (&e == locked) ? MinimapLayout::SEL_SCALE : 1.f);
        if (!e.isWreck()) m_minimapContacts.push_back({idx, c + d});   // 残骸不可选
    }

    const FireControl& fc = world.player->fireControl();
    for (const Missile& m : world.missiles) {
        if (m.isDead()) continue;
        const sf::Vector2f d = toMap(m.getPosition());
        const bool      enemy = (m.ownerType == 1);     // 约定：1 = 敌，0 = 玩家
        const sf::Color col   = enemy ? MISSILE_ENEMY : MISSILE_ALLY;
        if (enemy && fc.trackFor(m.getId()))
            pushRelVel(c + d, m.getVelocity() - selfVel, col);
        pushMissile(c + d, col);
    }

    // 批次提交：线 → 菱形 → 导弹（原逐枚顺序的图层关系不变：线在标记之下）
    if (m_mmVelLines.getVertexCount() > 0) window.draw(m_mmVelLines);
    if (m_mmDiamonds.getVertexCount() > 0) window.draw(m_mmDiamonds);
    if (m_mmMissiles.getVertexCount() > 0) window.draw(m_mmMissiles);

    // 自己：菱形画在导弹批次之上（保持原图层顺序）
    {
        const float h = SHIP_DIA * 0.5f;
        m_minimapDiamond.setPointCount(4);
        m_minimapDiamond.setPoint(0, {0.f, -h});
        m_minimapDiamond.setPoint(1, {h, 0.f});
        m_minimapDiamond.setPoint(2, {0.f, h});
        m_minimapDiamond.setPoint(3, {-h, 0.f});
        m_minimapDiamond.setPosition(c);
        m_minimapDiamond.setFillColor(SELF_COLOR);
        window.draw(m_minimapDiamond);
    }

    if (m_minimapLastClickS >= 0.f &&
        m_minimapClickClock.getElapsedTime().asSeconds() - m_minimapLastClickS > DBLCLICK_S) {
        m_minimapAuto = !m_minimapAuto;
        m_minimapLastClickS = -1.f;
    }
    m_minimapModeText.setText(m_minimapAuto ? "AUTO" : "MANUAL");
    m_minimapModeText.setCharacterSize(SCALE_TEXT_SIZE);
    m_minimapModeText.setColor(RING_TEXT);
    m_minimapModeText.setLeftCentered({c.x - curR, c.y + curR + MODE_LABEL_DY});
    m_minimapModeText.draw(window);
}
// ★ 命中区由 drawReadout 每帧建立（同准星/锁定缓存那套：绘制时才知道窗口尺寸）。
bool PlayingRenderer::toggleReadout(sf::Vector2i screenPos) {
    if (!m_readoutHitRect.contains(sf::Vector2f(screenPos))) return false;
    m_readoutOpen = !m_readoutOpen;
    return true;
}

bool PlayingRenderer::capturesMinimap(const sf::Vector2i& pixel) const {
    if (m_minimapR <= 0.f) return false;
    const sf::Vector2f p(static_cast<float>(pixel.x), static_cast<float>(pixel.y));
    const sf::Vector2f d = p - m_minimapCenter;
    return std::abs(d.x) <= m_minimapR && std::abs(d.y) <= m_minimapR;   // 方形命中
}

int PlayingRenderer::minimapHitTest(const sf::Vector2i& pixel) const {
    const sf::Vector2f p(static_cast<float>(pixel.x), static_cast<float>(pixel.y));
    int   best   = -1;
    float bestD2 = MinimapLayout::PICK_R * MinimapLayout::PICK_R;
    for (const MinimapContact& ct : m_minimapContacts) {
        const sf::Vector2f d = ct.screen - p;
        const float d2 = d.x * d.x + d.y * d.y;
        if (d2 <= bestD2) { bestD2 = d2; best = ct.enemyIndex; }
    }
    return best;
}

float PlayingRenderer::minimapRadius() const {
    return MinimapLayout::R * (m_minimapZoom ? MinimapLayout::ZOOM_SCALE : 1.f);
}

sf::Vector2f PlayingRenderer::minimapCenter(const sf::Vector2f& winSize) const {
    const float curR = minimapRadius();
    return sf::Vector2f(winSize.x - MinimapLayout::RIGHT_MARGIN - curR,
                        MinimapLayout::TOP_MARGIN + curR);
}

// 左键点在小地图方框内：0.2s 内第二击 = 双击（放大/还原）；否则延迟结算为单击（切模式）
bool PlayingRenderer::minimapClick(const sf::Vector2i& pixel) {
    if (!capturesMinimap(pixel)) return false;
    const float t = m_minimapClickClock.getElapsedTime().asSeconds();
    if (m_minimapLastClickS >= 0.f && t - m_minimapLastClickS <= MinimapLayout::DBLCLICK_S) {
        m_minimapZoom = !m_minimapZoom;
        m_minimapLastClickS = -1.f;
    } else {
        m_minimapLastClickS = t;
    }
    return true;
}

// ============================================================
// drawReadout — 底部组的遥测读数（与小地图解耦：直接 TextRender 到屏幕）
// ============================================================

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
    //   功率 = 【反应堆聚变功率】（snap.fusionPower_MW 存 MW，换回 W）。
    //   ★ 不是喷射功率 ½·T·Ve —— 那只是推力侧的一个切面，不是反应堆输出。
    const float accel_mps2 = snap.accel_gees * 9.8f;
    const float power_W    = snap.fusionPower_MW * 1e6f;

    // ── 锁定目标：连线(LOS)正交分解 ──
    //   r = 目标 − 玩家（连线）；u = r/|r|；v_rel = 目标速度 − 玩家速度
    //   接近速度 = −(v_rel·u)   （正 = 在接近，负 = 在拉开）
    //   水平速度 = v_rel 垂直于连线的分量模长（恒 ≥ 0，与接近/拉开无关）
    //   最近点：t = −(r·v_rel)/|v_rel|²；d = |r + v_rel·t|（垂直距离）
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
            dCpa_m = std::hypot(r.x + vr.x * tRaw, r.y + vr.y * tRaw);
        } else {
            dCpa_m = dist_m;                         // 相对静止：距离恒定 ⇒ 最近点距离 = 当前距离
        }
    }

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

    // 左缘 = 底部组锚点 + R + GAP_X；【底边】= 底部组锚点下缘（行块自下而上堆）
    const sf::Vector2f mc(BottomCenterLayout::mapCX(static_cast<float>(ws.x)),
                          BottomCenterLayout::mapCY(static_cast<float>(ws.y)));
    const float curR = MinimapLayout::R;
    const float x    = mc.x + curR + GAP_X;
    const float yBot = mc.y + curR;
    const float xVal = x + LABEL_W;

    const sf::FloatRect hitRect({x - 8.f, yBot - (ROW_H * ROW_COUNT + HANDLE_H)},
                                {HOVER_W + 8.f, ROW_H * ROW_COUNT + HANDLE_H});
    const sf::Vector2i mp = sf::Mouse::getPosition(window);
    const bool hovered = hitRect.contains(
        {static_cast<float>(mp.x), static_cast<float>(mp.y)});
    const bool expanded = m_readoutOpen || hovered;
    m_readoutHitRect = hitRect;   // 命中缓存：供 toggleReadout

    // ★ 加速度过大时，即使未展开也强制多画一行
    const bool forceAccel = (std::abs(accel_mps2) > FORCE_ACCEL_MPS2);
    const int  rows = expanded ? (tgt ? ROW_COUNT : ROW_SELF)
                               : (forceAccel ? 1 : 0);

    // ★ 行序【自下而上】：行 0 贴最底（紧贴句柄之上），即原列表上下倒置
    for (int i = 0; i < rows; ++i) {
        const float cy = yBot - HANDLE_H - ROW_H * (static_cast<float>(i) + 0.5f);
        ReadoutRow& row = m_readout[i];

        // 字号/颜色/静态标签只写一次
        if (!row.init) {
            // 行 0-1 = 本舰（自家仪表：雷达绿）；行 2+ = 锁定敌舰（威胁信息：标准红）
            const bool isTarget = (i >= ROW_SELF);
            row.label.setCharacterSize(FONT);
            row.value.setCharacterSize(FONT);
            row.label.setColor(isTarget ? TARGET_LABEL : LABEL);
            row.value.setColor(isTarget ? TARGET_VALUE : VALUE);
            row.label.setText(LABELS[i]);
            row.init = true;
        }

        row.label.setLeftCentered({x, cy});
        row.label.draw(window);
        row.value.setText(values[i]);
        row.value.setLeftCentered({xVal, cy});
        row.value.draw(window);
    }

    const float cx = x + HANDLE_TRI_W * 0.5f;
    const float cy = yBot - HANDLE_H * 0.5f;
    const float hw = HANDLE_TRI_W * 0.5f, hh = HANDLE_TRI_H * 0.5f;
    m_readoutTri.setPointCount(3);
    if (expanded) {
        m_readoutTri.setPoint(0, {0.f, -hh});   // 尖端朝上
        m_readoutTri.setPoint(1, {-hw,  hh});
        m_readoutTri.setPoint(2, { hw,  hh});
    } else {
        m_readoutTri.setPoint(0, {0.f,  hh});   // 尖端朝下
        m_readoutTri.setPoint(1, {-hw, -hh});
        m_readoutTri.setPoint(2, { hw, -hh});
    }
    m_readoutTri.setPosition({cx, cy});
    m_readoutTri.setFillColor(LABEL);
    window.draw(m_readoutTri);

    if (m_readoutOpen) {
        m_readoutUnderline.setSize({HANDLE_TRI_W, HANDLE_LOCK_TH});
        m_readoutUnderline.setPosition({cx - hw, cy + hh + HANDLE_LOCK_GAP});
        m_readoutUnderline.setFillColor(LABEL);
        window.draw(m_readoutUnderline);
    }
}

// ============================================================
// drawDamagePreview — 右下角护甲/模块损伤示意图
// ============================================================
// ★ 视图【只平移、不旋转】：船保持自身朝向 → 看到的就是船真实的样子。
// ★ 跨度取【本地包围盒对角线】× LOCAL_FIT：本地量旋转无关 ⇒ 转起来不"呼吸"；
//   且任意朝向都塞得下。方形面板 + 方形视图 ⇒ 不拉伸。
// ★ 无背板、无边框：直接叠在场景上。画完【留在预览视图上】，由调用方还原 uiView。

void PlayingRenderer::drawDamagePreview(sf::RenderWindow& window,
                                        const BattleWorld& world) {
    using namespace DamagePreviewLayout;
    if (!world.player) return;

    const ArmorSystem& armor = *world.player->getArmorSystem();
    const auto& plates = armor.GetPlates();
    if (plates.empty()) return;

    sf::Vector2f lo(1e30f, 1e30f), hi(-1e30f, -1e30f);
    auto grow = [&](const sf::Vector2f& v) {
        lo.x = std::min(lo.x, v.x); lo.y = std::min(lo.y, v.y);
        hi.x = std::max(hi.x, v.x); hi.y = std::max(hi.y, v.y);
    };
    for (const auto& p : plates) { grow(p.localA); grow(p.localB); }

    const float diag = std::hypot(hi.x - lo.x, hi.y - lo.y);
    if (!(diag > 0.f)) return;

    const sf::Vector2u ws = window.getSize();
    const float left = static_cast<float>(ws.x) - RIGHT_MARGIN - PANEL;
    const float top  = static_cast<float>(ws.y) - BOTTOM_MARGIN - PANEL;
    // 损坏列表在面板【左侧】：右缘 = 面板左缘 − LIST_GAP
    const float listRight = left - LIST_GAP;
    const float listLeft  = listRight - LIST_W;
    if (left < 0.f || top < 0.f || listLeft < 0.f) return;

    // ── 损坏模块列表：底边与面板下缘对齐，逐行【向上】生长 ──
    //   格式：模块名【左对齐】、状态词【右对齐】，两端分贴列表的左右缘。
    //   ★ 摧毁 = 功能失能，不等于"甲打烂了"：阈值按模块类型分档（反应堆仅 5%），
    //     所以这里会列出外观仍完好的模块 —— 列表说"功能没了"，预览说"甲还有多厚"。
    const float listBot = static_cast<float>(ws.y) - BOTTOM_MARGIN;   // = 面板下缘
    for (int i = 0, row = 0; i < armor.GetModuleCount(); ++i) {
        if (!armor.IsModuleDestroyed(i)) continue;
        const ModuleDef* def = armor.GetModuleDef(i);
        if (!def) continue;                          // 越界返回 nullptr（API 契约）

        const float cy = listBot - ROW_H * (static_cast<float>(row) + 0.5f);
        if (cy < 0.f) break;                         // 顶出窗口就停，不画半行

        // 行池：同一行永远是同一个模块 ⇒ 文字不变时不再重排
        if (static_cast<std::size_t>(row) >= m_dmgNames.size())
            m_dmgNames.resize(static_cast<std::size_t>(row) + 1);
        TextRender& nameText = m_dmgNames[static_cast<std::size_t>(row)];
        nameText.setCharacterSize(FONT);
        nameText.setColor(HUDLayout::TEXT_DANGER);
        nameText.setText(def->name);
        nameText.setLeftCentered({listLeft, cy});   // 左缘贴列表左缘
        nameText.draw(window);

        m_dmgState.setCharacterSize(FONT);
        m_dmgState.setColor(HUDLayout::TEXT_DANGER);
        m_dmgState.setText("损坏");
        m_dmgState.setLeftCentered(
            {listRight - m_dmgState.getLocalBounds().size.x, cy});
        m_dmgState.draw(window);

        ++row;
    }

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


void PlayingRenderer::drawLevelOverlay(sf::RenderWindow& window,
                                       const Levels::LevelSession& level,
                                       const RenderSystems& fx) {
    const sf::Vector2f winSize(static_cast<float>(window.getSize().x),
                               static_cast<float>(window.getSize().y));

    if (level.frozen()) {
        fx.endPanel.layoutForWindow(window);
        const sf::View saved = window.getView();
        window.setView(UiTheme::canvasView(window));
        fx.endPanel.render(window);
        window.setView(saved);
        return;
    }

    const Levels::Condition* step = level.currentStep();
    const float cx = winSize.x * 0.5f;

    // ── 排版：只有【步骤换了 / 窗口宽度变了】才做一次；每帧不再碰字符串与字距 ──
    if (step != m_stepShown || cx != m_stepCx) {
        m_stepShown = step;
        m_stepCx    = cx;

        m_objLabel.setText("OBJECTIVE");
        m_objLabel.setCharacterSize(13);
        m_objLabel.setLetterSpacing(2.0f);
        m_objLabel.setColor(Palette::alpha(Palette::WHITE, Palette::A_LABEL));
        m_objLabel.setCentered({cx, 72.f});
        m_objHalfW = m_objLabel.getLocalBounds().size.x * 0.5f;

        // 无当前步骤时清空正文（下次有步骤会重新排版）
        fx.stepText.setText(step ? step->text : "");
        fx.stepText.setCharacterSize(28);
        fx.stepText.setLetterSpacing(1.05f);
        fx.stepText.setColor(Palette::alpha(Palette::WHITE, Palette::A_EMPH));
        fx.stepText.setCentered({cx, 118.f});
    }
    if (!step) return;

    m_objLabel.draw(window);

    const float wing = 320.f;
    UiTheme::drawHLine(window, cx - wing, cx - m_objHalfW - 18.f, 72.f,
                       Palette::alpha(Palette::WHITE, Palette::A_TRACE), 1.f);
    UiTheme::drawHLine(window, cx + m_objHalfW + 18.f, cx + wing, 72.f,
                       Palette::alpha(Palette::WHITE, Palette::A_TRACE), 1.f);

    fx.stepText.draw(window);
}
