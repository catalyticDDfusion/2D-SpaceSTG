#include "PlayingRenderer.h"
#include "Camera.h"
#include "ScreenFlash.h"
#include "FireControl.h"          // ★ 临时任务：敌方导弹瞄准框的处置配色数据源
#include "../entities/Bullet.h"   // 小地图弹药标记：GetPosition / IsAlive / getOwnerType
#include "../entities/Missile.h"  // 小地图弹药标记：getPosition / isDead / ownerType
#include "../levels/LevelSession.h"
#include "../ui/layout/DefaultLayout.h"   // MinimapLayout（小地图常量）
#include <algorithm>              // std::min / std::max（世界层绘制）
#include <cmath>                  // std::sqrt / std::atan2（相对速度矢量）、std::hypot（小地图量程）
#include <cstdio>                 // std::snprintf（小地图比例尺数字）

// 小地图常量（与 ReactorTelegraph.cpp 用 TelegraphLayout 同一风格）
using namespace MinimapLayout;
// 左下角舰船状态面板的常量（命名与 MinimapLayout 无重叠，故可安全同时 using）
using namespace ShipStatusLayout;

namespace {

// 模块的显示名（中文）
// ★ 只用【类型】与【名字里的关键字】推，不改任何数据 —— 若将来要精确到每个模块，
//   正确做法是在舰船配置里给模块加一个显示名字段，而不是把名字表写死在代码里。
// ★ 先按关键字匹配（能区分"水罐/氘罐""主炮/近防炮"这类同类不同物），
//   匹配不上再退回【类型】的通用中文名，故永远不会显示成英文标识符。
const char* moduleLabelZh(const std::string& name, ModuleType type) {
    struct Kw { const char* key; const char* zh; };
    static const Kw kKw[] = {
        {"CIWS",           "近防炮"},
        {"Cannon",         "主炮"},
        {"interceptor",    "拦截弹库"},
        {"launcher",       "发射器"},
        {"mag_",           "弹库"},
        {"hull_crew",      "乘员舱"},
        {"tank_h2o",       "水罐"},
        {"tank_deut",      "氘罐"},
        {"engine_fusion",  "聚变引擎"},
        {"engine",         "引擎"},
        {"nozzle",         "喷管"},
        {"reactor",        "反应堆"},
        {"sensor",         "传感器"},
    };
    for (const Kw& kw : kKw) {
        if (name.find(kw.key) != std::string::npos) return kw.zh;
    }
    switch (type) {
        case ModuleType::Structure:    return "结构件";
        case ModuleType::Attack:       return "武器";
        case ModuleType::PowerGen:     return "反应堆";
        case ModuleType::PowerStorage: return "储能";
        case ModuleType::Crew:         return "乘员舱";
        case ModuleType::Propulsion:   return "推进";
        case ModuleType::Ammo:         return "弹药库";
    }
    return "模块";
}

// 模块的归一化损伤 0..1（1 = 刚好达到该模块类型的失能阈值）
// ★ 取"所有甲片里最坏的那一片"而不是平均：sim 自己就是这么判模块失效的
//   （IsPlateFatalToModule：任一甲片 DestroyedRatio 超过阈值 → DestroyModule），
//   同口径才不会出现"面板说好好的、其实模块已经废了"。
float moduleDamageNorm(const ArmorSystem& armor, int moduleId, ModuleType type) {
    const float thresh = ModuleBreachThreshold(type);
    if (thresh <= 0.f) return 0.f;
    float worst = 0.f;
    for (const ArmorPlate& p : armor.GetPlates()) {
        if (p.moduleId != moduleId) continue;
        const float r = p.DestroyedRatio() / thresh;
        if (r > worst) worst = r;
    }
    return std::min(worst, 1.f);
}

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
    // ★ 炮弹【不再进 bloom】（按指示：AP 是曳光弹，要清晰的轨迹、尽可能没有光晕）：
    //   bloom 出来是一团糊开的黄色光晕，且其模糊半径是全局共享的，没法给单发子弹收小。
    //   故炮弹改为世界层直接画细条带（Bullet::drawTracer）。
    //   破片仍走 bloom —— 它们是碎片闪光，不是曳光。
    for (const auto& bullet : world.bullets)
        bullet.drawTracer(window, camera.zoom());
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

    // ── 小地图：底部中央贴地 ──
    // 放在 HUD 之后 → 盖住 HUD；放在准星之前 → 鼠标指针仍是交互主体。
    drawMinimap(window, world, camera.zoom());
    drawShipStatus(window, world);   // 左下角：放大的己舰 + 右侧逐模块状态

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
// drawMinimap — 正下方圆形小地图：我方恒在圆心，敌方按相对位置与相对速度
// ============================================================
// ★ 形态：圆形、【正下方】、【我方在圆心】。
//   映射 = 以玩家为原点 + 量程随主视图缩放（RANGE_BASE_M × zoom）：
//     屏幕偏移 = (实体世界坐标 − 玩家世界坐标) × (R / 实际量程)
//   超出量程的敌人**贴到圆缘**而不是消失 —— 保留"威胁在哪个方位"这个信息。
// ★ 敌方另画一根【相对速度矢量】：方向 = v敌 − v己、长度 ∝ |v_rel|，
//   于是"相对方向"与"相对速度"由同一根线的指向与长短表达（见 MinimapLayout）。
// ★ 已去掉 "1 km" 比例尺（按指示）。
// ★ 不做 y 翻转：世界与屏幕的 y 都向下，故 ShipEntity::getAngle()（0 = +x，顺时针）
//   可直接当三角旋转角，与 ShipRenderer 的朝向约定一致。

void PlayingRenderer::drawMinimap(sf::RenderWindow& window, const BattleWorld& world,
                                  float cameraZoom) {
    if (!world.player) return;   // 世界未装配（与 PlayingState::render 的早退条件一致）

    const sf::Vector2f winSize(static_cast<float>(window.getSize().x),
                               static_cast<float>(window.getSize().y));
    // 圆心：正下方（水平居中、贴下缘）。我方恒画在这个点上。
    const sf::Vector2f c(winSize.x * 0.5f, winSize.y - BOTTOM_MARGIN - R);
    // 量程 = 主视图【可见范围】的若干倍（按指示：小地图始终比视野大很多）。
    // 主视图世界尺寸 = 窗口像素 × zoom，取其半对角线（中心→屏幕角），再乘系数。
    const float viewHalfDiag = 0.5f * std::hypot(winSize.x * cameraZoom,
                                                 winSize.y * cameraZoom);
    const float rangeM = viewHalfDiag * MINIMAP_RANGE_FACTOR;
    const float s = R / rangeM;   // 像素 / 世界单位
    // 命中缓存：与 aimBox 同一手法（绘制时建立、输入时消费）
    m_minimapCenter = c;
    m_minimapR      = R;

    // ── 1) 圆缘（只描边，不填充）──
    m_minimapCircle.setRadius(R);
    m_minimapCircle.setOrigin({R, R});
    m_minimapCircle.setPosition(c);
    m_minimapCircle.setFillColor(sf::Color::Transparent);
    m_minimapCircle.setOutlineThickness(BORDER_THICK);
    m_minimapCircle.setOutlineColor(BORDER);
    window.draw(m_minimapCircle);

    // ── 2) 三角：本地形状（尖端朝 +x）逐次设定，靠位姿变换复用 ──
    const sf::Vector2f selfPos = world.player->getPosition();
    const sf::Vector2f selfVel = world.player->getVelocity();   // 相对速度矢量的基准
    const float lim = R - EDGE_PAD;   // 贴边内缩，避免三角压住圆缘

    auto plot = [&](const sf::Vector2f& worldPos, float angleDeg, bool self) -> sf::Vector2f {
        sf::Vector2f d = (worldPos - selfPos) * s;
        const float len = d.length();
        if (len > lim) d *= (lim / len);   // 超出量程 → 贴圆缘（保留方位）
        const float L  = self ? SELF_LEN : TRI_LEN;
        const float Wh = self ? SELF_HALF_W : TRI_HALF_W;
        m_minimapTri.setPointCount(3);
        m_minimapTri.setPoint(0, {L * 0.5f, 0.f});          // 尖端 = 朝向
        m_minimapTri.setPoint(1, {-L * 0.5f, -Wh});
        m_minimapTri.setPoint(2, {-L * 0.5f, Wh});
        m_minimapTri.setPosition(c + d);
        m_minimapTri.setRotation(sf::degrees(angleDeg));    // 0 = +x，顺时针为正
        m_minimapTri.setFillColor(self ? SELF_COLOR : ENEMY_COLOR);
        window.draw(m_minimapTri);
        return d;   // 供相对速度矢量接线（从三角出发）
    };

    // ── 3) 弹药标记（按指示：炮弹=小圆点、导弹=小长方形）──
    // ★ 类型用【形状】区分、归属用【颜色】区分（同己方绿 / 敌方红），与舰船三角同一套配色。
    //   三级大小按面积分档：炮弹点 7.1 < 导弹 15 ≪ 敌舰三角 40.5（见 MinimapLayout）。
    // ★ 超出量程一律【贴到圆缘】（雷达惯例）：远处来袭的导弹会挂在边缘，
    //   而那恰恰是最有用的一条预警。
    // ★ 只画 bullets【不画 fragments】：破片是穿甲产物、一发能生成几十片，
    //   全画上去只会糊成一团；"炮弹"指的也是炮弹本身。
    auto plotOrdnance = [&](const sf::Vector2f& worldPos, bool missile, bool friendly) {
        sf::Vector2f d = (worldPos - selfPos) * s;
        const float len = d.length();
        if (len > lim) d *= (lim / len);            // 超出量程 → 贴圆缘
        const sf::Color col = friendly ? SELF_COLOR : ENEMY_COLOR;
        if (missile) {
            m_minimapRect.setSize({MISSILE_RECT_W, MISSILE_RECT_H});
            m_minimapRect.setOrigin({MISSILE_RECT_W * 0.5f, MISSILE_RECT_H * 0.5f});
            m_minimapRect.setPosition(c + d);
            m_minimapRect.setFillColor(col);
            window.draw(m_minimapRect);
        } else {
            m_minimapDot.setRadius(BULLET_DOT_R);
            m_minimapDot.setOrigin({BULLET_DOT_R, BULLET_DOT_R});
            m_minimapDot.setPosition(c + d);
            m_minimapDot.setFillColor(col);
            window.draw(m_minimapDot);
        }
    };

    // 弹药画在舰船之前 → 舰船永远压在最上层（舰船是更重要的信息）。
    // ownerType 约定：0 = 玩家 / 1 = 敌 / -1 = 残骸（见 ShipEntity）。
    for (const Bullet& b : world.bullets) {
        if (!b.IsAlive()) continue;                 // 已定格/待清理的弹不画
        plotOrdnance(b.GetPosition(), false, b.getOwnerType() == 0);
    }
    for (const Missile& m : world.missiles) {
        if (m.isDead()) continue;
        plotOrdnance(m.getPosition(), true, m.ownerType == 0);
    }

    // ── 4) 敌方【相对速度矢量】：方向 = v敌 − v己，长度 ∝ |v_rel| ──
    // 与位置共用同一套 px/m，故"长度"= 照当前相对速度再飞 VEL_LOOKAHEAD_S 秒的相对位移。
    // 裁到圆内：解射线-圆相交 |p + t·û| = R−EDGE_PAD，取较远的交点，
    // 这样线永远不会插出小地图去压住两侧的状况条。
    const float rmax = R - EDGE_PAD;
    auto plotRelVel = [&](const sf::Vector2f& from, const sf::Vector2f& vRel) {
        const float relSpeed = vRel.length();                  // m/s
        if (relSpeed < VEL_DEADZONE_MPS) return;               // 基本静止 → 无线可画
        const sf::Vector2f u(vRel.x / relSpeed, vRel.y / relSpeed);
        // 长度 ∝ 相对速度，但设下限：纯线性时慢速目标会不足 1px 而整根消失（实测踩到）
        const float len = std::max(relSpeed * s * VEL_LOOKAHEAD_S, VEL_MIN_DRAW_PX);

        const sf::Vector2f p = from - c;
        // 沿 dir 从 from 出发在圆内还能走多远（射线-圆相交，取较远的交点）
        auto room = [&](const sf::Vector2f& dir) {
            const float b    = p.x * dir.x + p.y * dir.y;
            const float cc   = p.x * p.x + p.y * p.y - rmax * rmax;
            const float disc = b * b - cc;
            if (disc < 0.f) return 0.f;          // 起点已在圆外
            const float t = -b + std::sqrt(disc);
            return t > 0.f ? t : 0.f;
        };

        // ★ 前方没有余地时改画"箭头落在三角上、尾巴朝内"：典型情形是敌人在量程外被
        //   贴到圆缘、且正【向外】走 —— 从圆缘沿 u 已经没有可走的路（room=0），
        //   若直接 return，这类敌人就完全看不到相对运动。反向取余地后
        //   "指向"仍然可读（箭头朝向 = 相对速度方向），只是尾巴甩进圆内。
        bool  forward = true;
        float segLen  = std::min(len, room(u));
        if (segLen < VEL_MIN_DRAW_PX) {
            forward = false;
            segLen  = std::min(len, room(sf::Vector2f(-u.x, -u.y)));
            if (segLen < VEL_MIN_DRAW_PX) return;   // 连内侧都没地方（正常不会发生）
        }
        const sf::Vector2f head = forward ? (from + u * segLen) : from;
        const sf::Vector2f tail = head - u * segLen;

        const float ang = std::atan2(u.y, u.x);
        // 线身：origin 取"左中"，旋转即绕 tail 伸出 segLen
        m_minimapVelLine.setSize({segLen, VEL_LINE_THICK});
        m_minimapVelLine.setOrigin({0.f, VEL_LINE_THICK * 0.5f});
        m_minimapVelLine.setPosition(tail);
        m_minimapVelLine.setRotation(sf::radians(ang));
        m_minimapVelLine.setFillColor(VEL_COLOR);
        window.draw(m_minimapVelLine);

        // 箭头：与实体三角同法——本地形状（尖朝 +x）设一次，再摆到线头
        m_minimapVelHead.setPointCount(3);
        m_minimapVelHead.setPoint(0, {VEL_HEAD_LEN * 0.5f, 0.f});
        m_minimapVelHead.setPoint(1, {-VEL_HEAD_LEN * 0.5f, -VEL_HEAD_HALF_W});
        m_minimapVelHead.setPoint(2, {-VEL_HEAD_LEN * 0.5f, VEL_HEAD_HALF_W});
        m_minimapVelHead.setPosition(head);
        m_minimapVelHead.setRotation(sf::radians(ang));
        m_minimapVelHead.setFillColor(VEL_COLOR);
        window.draw(m_minimapVelHead);
    };

    // 敌人在先、己方最后 → 己方永远压在最上层。
    // 残骸不画（与 drawWorldLayers 的 isWreck 过滤一致）：死舰会永久留在场上。
    // ★ 同时记下每个敌舰标记的屏幕位置 → 供 minimapHitTest 点选（按指示只敌方舰船可选）。
    //   序号按 enemies 全表递增（含残骸），这样调用方能直接把序号映射回同一张表。
    m_minimapContacts.clear();
    int enemyIndex = 0;
    for (const ShipEnemy& e : world.enemies) {
        const int idx = enemyIndex++;
        if (e.isWreck()) continue;
        const sf::Vector2f d = plot(e.getPosition(), e.getAngle(), false);
        plotRelVel(c + d, e.getVelocity() - selfVel);
        m_minimapContacts.push_back({idx, c + d});
    }
    plot(selfPos, world.player->getAngle(), true);

    // ── 5) 比例尺：圆顶上方一根带端帽的横线 + 动态数字 ──
    // 横线长 = R 像素 ≡ 一个量程，故"线有多长就代表多远"，与数字自洽。
    // 量程随滚轮变 → 文字必须每帧按当前量程重算（不能写死）。
    const float scaleBarY = c.y - R - SCALE_DY;
    m_minimapScaleBar.setSize({R, SCALE_THICK});
    m_minimapScaleBar.setPosition({c.x - R * 0.5f, scaleBarY});
    m_minimapScaleBar.setFillColor(SCALE_TEXT);
    window.draw(m_minimapScaleBar);

    m_minimapScaleCap.setSize({SCALE_THICK, SCALE_CAP_H});   // 端帽复用同一矩形画两次
    m_minimapScaleCap.setFillColor(SCALE_TEXT);
    for (float capX : {c.x - R * 0.5f, c.x + R * 0.5f}) {
        m_minimapScaleCap.setPosition({capX, scaleBarY + (SCALE_THICK - SCALE_CAP_H) * 0.5f});
        window.draw(m_minimapScaleCap);
    }

    char scaleTxt[32];
    std::snprintf(scaleTxt, sizeof(scaleTxt), "%.1f km", rangeM / 1000.f);
    m_minimapScale.setCharacterSize(SCALE_FONT);
    m_minimapScale.setText(scaleTxt);
    m_minimapScale.setColor(SCALE_TEXT);
    m_minimapScale.setCentered({c.x, scaleBarY - SCALE_TEXT_DY});
    m_minimapScale.draw(window);

    // ── 6) 已选目标的属性与详情（按指示：点选小地图上的敌方舰船后显示）──
    // ★ 只有【敌方舰船】可被选中（据设计），故这里也只对敌舰显示。
    //   详情取自该舰自己的 snapshot()（sim→上层的只读契约），不另开取数途径。
    if (Body* locked = world.player->fireControl().lockedShip()) {
        const ShipEnemy* foe = nullptr;
        for (const ShipEnemy& e : world.enemies) {
            if (&e == locked) { foe = &e; break; }
        }
        if (foe) {
            const TelemetrySnapshot ts = foe->snapshot();
            const float dist   = (foe->getPosition() - selfPos).length();
            const float relSpd = (foe->getVelocity() - selfVel).length();
            int aliveMainGuns = 0;
            for (const auto& t : ts.mainGuns) if (t.alive) ++aliveMainGuns;

            char l1[48], l2[64], l3[64], l4[64];
            std::snprintf(l1, sizeof(l1), "已选定目标");
            std::snprintf(l2, sizeof(l2), "距离 %.0f m   接近率 %.0f m/s", dist, relSpd);
            std::snprintf(l3, sizeof(l3), "航速 %.0f m/s   乘员 %.0f%%", ts.speed_mps, ts.crewHP);
            std::snprintf(l4, sizeof(l4), "主炮 %d/%d   导弹 %d", aliveMainGuns,
                          static_cast<int>(ts.mainGuns.size()), ts.missileCount);
            const char* lines[4] = {l1, l2, l3, l4};

            // 四行贴在【小地图上方】，再往上让开比例尺那一条（故起点再抬 50px）
            const float topY = c.y - R - 50.f - INFO_LINE_H * 3.f;
            m_minimapInfo.setCharacterSize(INFO_FONT);
            for (int i = 0; i < 4; ++i) {
                m_minimapInfo.setText(lines[i]);
                m_minimapInfo.setColor(i == 0 ? INFO_ACCENT : INFO_TEXT);
                m_minimapInfo.setCentered({c.x, topY + INFO_LINE_H * static_cast<float>(i)});
                m_minimapInfo.draw(window);
            }
        }
    }
}

bool PlayingRenderer::capturesMinimap(const sf::Vector2i& pixel) const {
    if (m_minimapR <= 0.f) return false;         // 还没画过（首帧）→ 不拦
    const sf::Vector2f p(static_cast<float>(pixel.x), static_cast<float>(pixel.y));
    return (p - m_minimapCenter).length() <= m_minimapR;
}

// ============================================================
// drawShipStatus — 左下角：放大的己舰 + 右侧逐模块状态
// ============================================================
// ★ 左边把玩家舰船【放大】画出来：复用 ShipEntity::draw，连带复用 ArmorSystem 既有的
//   损伤着色（GetPlateColor），所以"哪块甲片被打坏了"在面板上直接看得见 —— 不新造渲染路径。
// ★ 右边逐模块列 名称 + 状态。数据全部经 world.player->getArmorSystem() 只读取用。
//   取经渲染器读而不是往 TelemetrySnapshot 加字段：面板本来就住在渲染器里，
//   而渲染器已经能读 world 的只读状态（lockedShip() 等），不必为此动跨层契约。

void PlayingRenderer::drawShipStatus(sf::RenderWindow& window, BattleWorld& world) {
    if (!world.player) return;

    const ArmorSystem& armor = *world.player->getArmorSystem();
    const int n = armor.GetModuleCount();
    if (n <= 0) return;                       // 没有模块 → 整块不画

    const sf::Vector2u ws = window.getSize();
    const float winW = static_cast<float>(ws.x);
    const float winH = static_cast<float>(ws.y);
    if (winW <= 0.f || winH <= 0.f) return;

    // 面板高 = 舰船框与文字列取高；整块贴左下角；船框在其中垂直居中
    const float listH   = static_cast<float>(n) * ROW_H;
    const float bodyH   = std::max(SHIP_BOX, listH);
    const float top     = winH - MARGIN_Y - bodyH;
    const float shipTop = top + (bodyH - SHIP_BOX) * 0.5f;

    // ── 1) 放大的舰船：View 把"船所在的世界区域"映进面板的正方形 ──
    //    与 HudWindow 的 viewport 裁剪同一套手法，只是这次把视口缩得很小 = 放大。
    const sf::FloatRect aabb = world.player->getBounds();
    if (aabb.size.x > 0.f && aabb.size.y > 0.f) {
        const sf::View saved = window.getView();
        sf::View v = saved;
        v.setViewport(sf::FloatRect({MARGIN_X / winW, shipTop / winH},
                                    {SHIP_BOX / winW, SHIP_BOX / winH}));
        const float side = std::max(aabb.size.x, aabb.size.y) * SHIP_BOX_MARGIN;
        v.setSize({side, side});
        v.setCenter({aabb.position.x + aabb.size.x * 0.5f,
                     aabb.position.y + aabb.size.y * 0.5f});
        window.setView(v);
        world.player->draw(window);
        window.setView(saved);   // ★ 必须先恢复：下面的外框/文字用的是 UI 像素坐标
    }

    // ★ 只描边、不填充：RectangleShape 的默认填充是【纯白】。忘了设就会把整块涂白，
    //   把刚画好的舰船整个盖住 —— 曾真实踩到，白区 170×170 一个像素不差。
    m_shipStatusFrame.setFillColor(sf::Color::Transparent);
    m_shipStatusFrame.setOutlineThickness(FRAME_THICK);
    m_shipStatusFrame.setOutlineColor(FRAME);
    m_shipStatusFrame.setSize({SHIP_BOX, SHIP_BOX});
    m_shipStatusFrame.setPosition({MARGIN_X, shipTop});
    window.draw(m_shipStatusFrame);

    // ── 2) 右侧：逐模块 色块 + 名称 + 状态 ──
    const float textX   = MARGIN_X + SHIP_BOX + GAP;
    const bool  blinkOn = std::fmod(m_blinkClock.getElapsedTime().asSeconds(), BLINK_PERIOD)
                          < BLINK_PERIOD * 0.5f;   // 前半周期白、后半周期红

    m_shipStatusText.setCharacterSize(FONT);
    for (int i = 0; i < n; ++i) {
        const ModuleDef* def = armor.GetModuleDef(i);
        if (!def) continue;

        const float health = 1.f - moduleDamageNorm(armor, i, def->type);
        sf::Color   col;
        const char* word;
        if      (health >= T_FULL)   { col = GRAY;        word = "正常"; }
        else if (health >= T_LIGHT)  { col = SOFT_YELLOW; word = "轻度"; }
        else if (health >= T_MEDIUM) { col = TERRACOTTA;  word = "中度"; }
        else if (health >  0.f)      { col = SOFT_RED;    word = "重度"; }
        else                         { col = UNABLE;      word = "失效"; }

        const float cy = top + static_cast<float>(i) * ROW_H + ROW_H * 0.5f;

        // 状态色块：失效档是纯黑，暗底上看不见 → 只给这一档补一圈细描边
        m_shipStatusSwatch.setSize({SWATCH, SWATCH});
        m_shipStatusSwatch.setPosition({MARGIN_X, cy - SWATCH * 0.5f});
        m_shipStatusSwatch.setFillColor(col);
        m_shipStatusSwatch.setOutlineThickness(health <= 0.f ? 1.f : 0.f);
        m_shipStatusSwatch.setOutlineColor(TEXT);
        window.draw(m_shipStatusSwatch);

        // 失效档：整行文字 白↔红 闪烁（按指示）；其余档用本档颜色
        m_shipStatusText.setColor(health <= 0.f ? (blinkOn ? BLINK_ON : SOFT_RED) : col);

        m_shipStatusText.setText(moduleLabelZh(def->name, def->type));
        m_shipStatusText.setLeftCentered({textX, cy});
        m_shipStatusText.draw(window);

        m_shipStatusText.setText(word);
        m_shipStatusText.setLeftCentered({textX + STATUS_DX, cy});
        m_shipStatusText.draw(window);
    }
}

int PlayingRenderer::minimapHitTest(const sf::Vector2i& pixel) const {
    const sf::Vector2f p(static_cast<float>(pixel.x), static_cast<float>(pixel.y));
    int   best    = -1;
    float bestD2  = PICK_R * PICK_R;
    for (const MinimapContact& ct : m_minimapContacts) {
        const sf::Vector2f d = ct.screen - p;
        const float d2 = d.x * d.x + d.y * d.y;
        if (d2 <= bestD2) { bestD2 = d2; best = ct.enemyIndex; }   // 取最近的一个
    }
    return best;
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
