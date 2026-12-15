#include "PlayingRenderer.h"
#include "Camera.h"
#include "core/ScreenFlash.h"
#include "FireControl.h"
#include "../core/Body.h"                 // 火控/锁定目标接口（Body）
#include "../core/Constants.h"            // Const::PI（小地图中心十字旋转）
#include "../levels/LevelSession.h"
#include "../core/Palette.h"              // 配色真源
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
constexpr float kProjectileTrailWindow_s = 0.05f;  // 玩家/敌方射弹识别曳光的覆盖时长 (s)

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

    // 玩家/敌方射弹的系统识别轨迹：等宽、等 alpha 的直线；起点/斜率取初始化快照，
    // 线头接实际弹体。尾端只沿冻结轨迹向前推进，弹龄不足一个窗口时停在起始点。
    m_projectileTrails.clear();
    const float trailWindow = kProjectileTrailWindow_s;
    for (const auto& b : world.bullets) {
        const int owner = b.getOwnerType();
        if (!b.hasSystemTrail() || (owner != 0 && owner != 1)) continue;
        const float age = b.systemTrailAge();
        if (age <= 0.f) continue;

        const float tailAge = std::max(0.f, age - trailWindow);
        const sf::Vector2f tail = b.systemTrailStart()
                                + b.systemTrailRelVel() * tailAge;
        const sf::Vector2f head = b.GetPosition() - playerNow;
        const sf::Color col = Palette::alpha(
            (owner == 0) ? Palette::ALLY_MISSILE : Palette::ENEMY_MISSILE, 200);
        m_projectileTrails.append(sf::Vertex{tail, col});
        m_projectileTrails.append(sf::Vertex{head, col});
    }

    if (m_missileTrails.getVertexCount() > 0 ||
        m_projectileTrails.getVertexCount() > 0) {
        // ★ 拖尾顶点是玩家相对坐标 ⇒ 视图中心也减去玩家位置，两者相消，画面与绝对坐标一致。
        sf::View relView = worldView;
        relView.setCenter(worldView.getCenter() - playerNow);
        window.setView(relView);
        if (m_missileTrails.getVertexCount() > 0) window.draw(m_missileTrails);
        if (m_projectileTrails.getVertexCount() > 0) window.draw(m_projectileTrails);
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

    // 准心快捷读数：垫在所有 HUD 卡片之下（鼠标压到卡片上时被卡片盖住，不抢内容）
    m_crosshairReadout.draw(window, fx.snap);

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

    // ── 自绘准星（OS 光标已隐藏）：全场景最上层 ──
    // ★ 必须在 UI/结算面板之后画，指针是交互主体、不能被面板盖住。
    window.setView(camera.uiView());
    m_mouseCrosshair.drawAt(window, 1.5f);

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
    m_overlayMs[5] = ms(t5, t6);   // 准星 + 白屏
}
