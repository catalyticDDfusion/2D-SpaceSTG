#include "PlayingRenderer.h"
#include "ShipRenderer.h"
#include "FireControl.h"
#include "../core/Body.h"
#include "../core/Constants.h"
#include "../core/Palette.h"
#include "../ui/outputFormat.h"
#include "../ui/UiTheme.h"
#include "../ui/layout/DefaultLayout.h"
#include "../levels/LevelSession.h"
#include <SFML/System/Clock.hpp>
#include <cmath>
#include <algorithm>
#include <limits>

// ============================================================
// PlayingRendererHud — 游戏内 HUD 的绘制（小地图 / 遥测读数 / 损伤图 / 关卡目标字）
// ============================================================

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

    // 卡片：与其它 HUD 块同一套外观（标题行：左 = NAV，右 = 量程模式）
    const sf::FloatRect card(
        {winSize.x - RIGHT_MARGIN - (curR * 2.f + CARD_PAD * 2.f), CARD_TOP},
        {curR * 2.f + CARD_PAD * 2.f, CARD_HEADER + CARD_PAD * 2.f + curR * 2.f});
    UiTheme::drawPanel(window, card, HUDLayout::PANEL_FILL, HUDLayout::PANEL_LINE, 1.f);
    m_minimapTitle.setText("NAV");
    m_minimapTitle.setCharacterSize(HUDLayout::PANEL_TITLE_FONT);
    m_minimapTitle.setLetterSpacing(HUDLayout::PANEL_TITLE_TRACK);
    m_minimapTitle.setColor(Palette::alpha(Palette::WHITE, Palette::A_LABEL));
    m_minimapTitle.setLeftCentered({card.position.x + CARD_PAD,
                                    card.position.y + CARD_HEADER * 0.5f});
    m_minimapTitle.draw(window);
    UiTheme::drawHLine(window, card.position.x + CARD_PAD,
                       card.position.x + card.size.x - CARD_PAD,
                       card.position.y + CARD_HEADER - 1.f, HUDLayout::PANEL_RULE, 1.f);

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
    {
        const float modeW = m_minimapModeText.getLocalBounds().size.x;
        m_minimapModeText.setLeftCentered(
            {card.position.x + card.size.x - CARD_PAD - modeW,
             card.position.y + CARD_HEADER * 0.5f});
    }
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
    return sf::Vector2f(
        winSize.x - MinimapLayout::RIGHT_MARGIN - MinimapLayout::CARD_PAD - curR,
        MinimapLayout::CARD_TOP + MinimapLayout::CARD_HEADER
            + MinimapLayout::CARD_PAD + curR);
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
// drawReadout — 右上角 TELEMETRY 卡片（贴在小地图下方，标题行点击折叠）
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

    // 卡片：与小地图同宽、贴其下方；点标题行折叠（展开时显示全部行）
    const float curR  = minimapRadius();
    const float cardW = curR * 2.f + MinimapLayout::CARD_PAD * 2.f;
    const float x     = static_cast<float>(ws.x) - MinimapLayout::RIGHT_MARGIN - cardW;
    const float top   = MinimapLayout::CARD_TOP + MinimapLayout::CARD_HEADER
                      + MinimapLayout::CARD_PAD * 2.f + curR * 2.f
                      + HUDLayout::PANEL_GAP;
    const int   rows  = m_readoutOpen ? (tgt ? ROW_COUNT : ROW_SELF) : 0;
    const float cardH = HUDLayout::PANEL_HEADER_H
                      + (rows > 0 ? TOP_GAP + ROW_H * static_cast<float>(rows)
                                        + HUDLayout::PANEL_PAD : 0.f);
    const sf::FloatRect card({x, top}, {cardW, cardH});
    UiTheme::drawPanel(window, card, HUDLayout::PANEL_FILL, HUDLayout::PANEL_LINE, 1.f);

    m_readoutTitle.setText("TELEMETRY");
    m_readoutTitle.setCharacterSize(TITLE_FONT);
    m_readoutTitle.setLetterSpacing(HUDLayout::PANEL_TITLE_TRACK);
    m_readoutTitle.setColor(Palette::alpha(Palette::WHITE, Palette::A_LABEL));
    m_readoutTitle.setLeftCentered({x + HUDLayout::PANEL_PAD,
                                    top + HUDLayout::PANEL_HEADER_H * 0.5f});
    m_readoutTitle.draw(window);

    // 右侧折叠指示：展开朝上 / 折叠朝下
    {
        const float cx = x + cardW - HUDLayout::PANEL_PAD - 6.f;
        const float cy = top + HUDLayout::PANEL_HEADER_H * 0.5f;
        const float hw = 6.f, hh = 4.f;
        m_readoutTri.setPointCount(3);
        if (rows > 0) {
            m_readoutTri.setPoint(0, {0.f, -hh});
            m_readoutTri.setPoint(1, {-hw, hh});
            m_readoutTri.setPoint(2, {hw, hh});
        } else {
            m_readoutTri.setPoint(0, {0.f, hh});
            m_readoutTri.setPoint(1, {-hw, -hh});
            m_readoutTri.setPoint(2, {hw, -hh});
        }
        m_readoutTri.setPosition({cx, cy});
        m_readoutTri.setFillColor(Palette::alpha(Palette::WHITE, Palette::A_TRACE));
        window.draw(m_readoutTri);
    }
    if (rows > 0) {
        UiTheme::drawHLine(window, x + HUDLayout::PANEL_PAD,
                           x + cardW - HUDLayout::PANEL_PAD,
                           top + HUDLayout::PANEL_HEADER_H - 1.f,
                           HUDLayout::PANEL_RULE, 1.f);
    }
    m_readoutHitRect = sf::FloatRect({x, top}, {cardW, HUDLayout::PANEL_HEADER_H});

    for (int i = 0; i < rows; ++i) {
        const float cy = top + HUDLayout::PANEL_HEADER_H + TOP_GAP
                       + ROW_H * (static_cast<float>(i) + 0.5f);
        ReadoutRow& row = m_readout[i];

        // 字号/颜色/静态标签只写一次
        if (!row.init) {
            // 行 0-1 = 本舰（自家仪表）；行 2+ = 锁定敌舰（威胁信息：红）
            const bool isTarget = (i >= ROW_SELF);
            row.label.setCharacterSize(FONT);
            row.value.setCharacterSize(FONT);
            row.label.setColor(isTarget ? TARGET_LABEL : LABEL);
            row.value.setColor(isTarget ? TARGET_VALUE : VALUE);
            row.label.setText(LABELS[i]);
            row.init = true;
        }

        row.label.setLeftCentered({x + HUDLayout::PANEL_PAD, cy});
        row.label.draw(window);
        row.value.setText(values[i]);
        const float vw = row.value.getLocalBounds().size.x;
        row.value.setLeftCentered({x + cardW - HUDLayout::PANEL_PAD - vw, cy});
        row.value.draw(window);
    }
}

// ============================================================
// drawDamagePreview — 右下角护甲/模块损伤示意图
// ============================================================
// ★ 视图【只平移、不旋转】：船保持自身朝向 → 看到的就是船真实的样子。
// ★ 跨度取【本地包围盒对角线】× LOCAL_FIT：本地量旋转无关 ⇒ 转起来不"呼吸"；
//   且任意朝向都塞得下。方形面板 + 方形视图 ⇒ 不拉伸。
// ★ 画完【留在预览视图上】，由调用方还原 uiView。

void PlayingRenderer::drawDamagePreview(sf::RenderWindow& window,
                                        const BattleWorld& world) {
    using namespace DamagePreviewLayout;
    if (!world.player) return;

    const ArmorSystem& armor = *world.player->getArmorSystem();
    const auto& plates = armor.GetPlates();
    if (plates.empty()) return;

    // ── 受损触发与计时：甲片侵蚀/减薄/毁块或模块健康退化增加才重新触发 ──
    const bool hadPlateBaseline =
        m_damageBaselineReady && m_plateDamagePrev.size() == plates.size();
    if (!hadPlateBaseline) m_plateDamagePrev.assign(plates.size(), 0.f);
    if (m_plateFlashStart.size() != plates.size())
        m_plateFlashStart.assign(plates.size(), -1.0e9f);
    const float now = m_damageTimelineClock.getElapsedTime().asSeconds();
    bool freshDamage = false;
    for (std::size_t i = 0; i < plates.size(); ++i) {
        const ArmorPlate& p = plates[i];
        float score = 0.f;
        for (const BlockInfo& block : p.blocks) {
            score += block.frontErosion_m + block.backErosion_m
                   + (block.destroyed ? p.originalThickness_m : 0.f);
        }
        score += std::max(0.f, p.originalThickness_m - p.maxThickness_m)
               * static_cast<float>(p.blocks.size());
        if (score > m_plateDamagePrev[i]) {
            freshDamage = true;
            m_plateFlashStart[i] = now;   // 只让本次新增损伤的甲片开始闪烁
        }
        m_plateDamagePrev[i] = score;
    }
    int moduleDamage = 0;
    for (int i = 0; i < armor.GetModuleCount(); ++i) {
        const ModuleDef* def = armor.GetModuleDef(i);
        if (!def) continue;
        if (def->health == ModuleHealth::DAMAGED) ++moduleDamage;
        else if (def->health == ModuleHealth::DESTROYED) moduleDamage += 2;
    }
    if (moduleDamage > m_moduleDamagePrev) freshDamage = true;
    m_moduleDamagePrev = moduleDamage;
    m_damageBaselineReady = true;

    if (freshDamage) {
        m_damagePreviewActive = true;
        m_damagePreviewClock.restart();
    }

    const sf::Vector2u ws = window.getSize();
    if (ws.x == 0u || ws.y == 0u) return;

    // ── 损伤图卡片（右下角）：平时只留 HULL 标题框，受损 4 秒或悬浮时展开 ──
    const float winW  = static_cast<float>(ws.x);
    const float winH  = static_cast<float>(ws.y);
    const float cardW = PANEL + CARD_PAD * 2.f;
    const float cardH = CARD_HEADER + CARD_PAD * 2.f + PANEL;
    const float cardX = winW - RIGHT_MARGIN - cardW;
    if (cardX < 0.f) return;

    // 先按上一帧的展开状态取命中矩形：鼠标停在展开卡内时，倒计时结束也不会收起。
    const bool wasExpanded = m_damagePreviewActive || m_damagePreviewHovered;
    const float currentH = wasExpanded ? cardH : COLLAPSED_H;
    const float currentY = winH - BOTTOM_MARGIN - currentH;
    const sf::Vector2f mouse = window.mapPixelToCoords(sf::Mouse::getPosition(window));
    m_damagePreviewHovered =
        sf::FloatRect({cardX, currentY}, {cardW, currentH}).contains(mouse);

    if (m_damagePreviewActive &&
        m_damagePreviewClock.getElapsedTime().asSeconds() >= SHOW_SECONDS) {
        m_damagePreviewActive = false;
    }
    const bool expanded = m_damagePreviewActive || m_damagePreviewHovered;
    const float shownH = expanded ? cardH : COLLAPSED_H;
    const float cardY = winH - BOTTOM_MARGIN - shownH;
    if (cardY < 0.f) return;

    UiTheme::drawPanel(window, sf::FloatRect({cardX, cardY}, {cardW, shownH}),
                       HUDLayout::PANEL_FILL, HUDLayout::PANEL_LINE, 1.f);
    m_hullTitle.setText("HULL");
    m_hullTitle.setCharacterSize(TITLE_FONT);
    m_hullTitle.setLetterSpacing(HUDLayout::PANEL_TITLE_TRACK);
    m_hullTitle.setColor(Palette::alpha(Palette::WHITE, Palette::A_LABEL));
    m_hullTitle.setLeftCentered({cardX + CARD_PAD,
        cardY + (expanded ? CARD_HEADER * 0.5f : shownH * 0.5f)});
    m_hullTitle.draw(window);
    if (!expanded) return;

    UiTheme::drawHLine(window, cardX + CARD_PAD, cardX + cardW - CARD_PAD,
                       cardY + CARD_HEADER - 1.f, HUDLayout::PANEL_RULE, 1.f);

    sf::Vector2f lo(1e30f, 1e30f), hi(-1e30f, -1e30f);
    auto grow = [&](const sf::Vector2f& v) {
        lo.x = std::min(lo.x, v.x); lo.y = std::min(lo.y, v.y);
        hi.x = std::max(hi.x, v.x); hi.y = std::max(hi.y, v.y);
    };
    for (const auto& p : plates) { grow(p.localA); grow(p.localB); }

    const float diag = std::hypot(hi.x - lo.x, hi.y - lo.y);
    if (!(diag > 0.f)) return;

    const float left = cardX + CARD_PAD;
    const float top  = cardY + CARD_HEADER + CARD_PAD;

    // ── 损坏模块卡片：贴损伤图左侧、底边对齐；没有损坏模块就不出现 ──
    //   ★ 摧毁 = 功能失能，不等于"甲打烂了"：阈值按模块类型分档（反应堆仅 5%），
    //     所以这里会列出外观仍完好的模块 —— 列表说"功能没了"，预览说"甲还有多厚"。
    int destroyed = 0;
    for (int i = 0; i < armor.GetModuleCount(); ++i)
        if (armor.IsModuleDestroyed(i) && armor.GetModuleDef(i)) ++destroyed;

    const float listX = cardX - LIST_GAP - LIST_CARD_W;
    if (destroyed > 0 && listX >= 0.f) {
        const float maxH = cardY + cardH - HUDLayout::SCREEN_MARGIN;
        const int fitRows = std::max(0, static_cast<int>(
            (maxH - CARD_HEADER - CARD_PAD * 2.f) / ROW_H));
        const int rows = std::min(destroyed, fitRows);
        const float listH = CARD_HEADER + CARD_PAD * 2.f + ROW_H * static_cast<float>(rows);
        const float listY = cardY + cardH - listH;   // 与损伤图卡片下缘对齐

        UiTheme::drawPanel(window, sf::FloatRect({listX, listY}, {LIST_CARD_W, listH}),
                           HUDLayout::PANEL_FILL, HUDLayout::PANEL_LINE, 1.f);
        m_dmgTitle.setText("DAMAGE");
        m_dmgTitle.setCharacterSize(TITLE_FONT);
        m_dmgTitle.setLetterSpacing(HUDLayout::PANEL_TITLE_TRACK);
        m_dmgTitle.setColor(Palette::alpha(Palette::DANGER, Palette::A_LABEL));
        m_dmgTitle.setLeftCentered({listX + CARD_PAD, listY + CARD_HEADER * 0.5f});
        m_dmgTitle.draw(window);
        UiTheme::drawHLine(window, listX + CARD_PAD, listX + LIST_CARD_W - CARD_PAD,
                           listY + CARD_HEADER - 1.f, HUDLayout::PANEL_RULE, 1.f);

        const float contentL = listX + CARD_PAD;
        const float contentR = listX + LIST_CARD_W - CARD_PAD;
        for (int i = 0, row = 0; i < armor.GetModuleCount() && row < rows; ++i) {
            if (!armor.IsModuleDestroyed(i)) continue;
            const ModuleDef* def = armor.GetModuleDef(i);
            if (!def) continue;                          // 越界返回 nullptr（API 契约）
            const float cy = listY + CARD_HEADER + CARD_PAD
                           + ROW_H * (static_cast<float>(row) + 0.5f);

            // 行池：同一行永远是同一个模块 ⇒ 文字不变时不再重排
            if (static_cast<std::size_t>(row) >= m_dmgNames.size())
                m_dmgNames.resize(static_cast<std::size_t>(row) + 1);
            TextRender& nameText = m_dmgNames[static_cast<std::size_t>(row)];
            nameText.setCharacterSize(FONT);
            nameText.setColor(Palette::alpha(Palette::DANGER, Palette::A_LABEL));
            nameText.setText(def->name);
            nameText.setLeftCentered({contentL, cy});
            nameText.draw(window);

            m_dmgState.setCharacterSize(FONT);
            m_dmgState.setColor(Palette::alpha(Palette::DANGER, Palette::A_EMPH));
            m_dmgState.setText("OFFLINE");
            m_dmgState.setLeftCentered(
                {contentR - m_dmgState.getLocalBounds().size.x, cy});
            m_dmgState.draw(window);
            ++row;
        }
    }

    sf::View pv;
    pv.setSize({diag * LOCAL_FIT, diag * LOCAL_FIT});
    pv.setCenter(armor.LocalToWorld((lo + hi) * 0.5f));
    pv.setViewport(sf::FloatRect({left / winW, top / winH},
                                 {PANEL / winW, PANEL / winH}));
    window.setView(pv);
    std::vector<sf::Color> plateFlash(plates.size(), sf::Color::Transparent);
    for (std::size_t i = 0; i < plates.size(); ++i) {
        const float elapsed = now - m_plateFlashStart[i];
        if (elapsed < 0.f || elapsed >= FLASH_SECONDS) continue;
        const int phase = static_cast<int>(elapsed / FLASH_HALF_PERIOD_SECONDS);
        plateFlash[i] = (phase % 2 == 0) ? Palette::DANGER : Palette::WHITE;
    }
    std::vector<BarrelRenderInfo> barrels;
    world.player->collectBarrels(barrels);
    ShipRenderer::draw(window, armor, {}, {}, barrels, world.player->isWreck(),
                       ShipRenderStyle::DamageSchematic, &plateFlash);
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

    // ── 上下文教学提示：无框、低对比度，贴在底部 PROPULSION 卡片上方 ──
    //    只在【步骤换了 / 窗口尺寸变了】时重新排版
    if (step != m_stepShown || cx != m_stepCx || winSize.y != m_stepWinH) {
        m_stepShown = step;
        m_stepCx    = cx;
        m_stepWinH  = winSize.y;

        // 无当前步骤时清空正文（下次有步骤会重新排版）
        fx.stepText.setText(step ? step->text : "");
        fx.stepText.setCharacterSize(22);
        fx.stepText.setLetterSpacing(1.05f);
        fx.stepText.setColor(Palette::alpha(Palette::WHITE, Palette::A_LABEL));

        if (step) {
            const sf::FloatRect textBox = fx.stepText.getLocalBounds();
            const float propTop = winSize.y - HUDLayout::SCREEN_MARGIN
                                - DualBarGaugeLayout::CARD_H;
            fx.stepText.setCentered(
                {cx, propTop - HUDLayout::PANEL_GAP - textBox.size.y * 0.5f});
        }
    }
    if (!step) return;

    fx.stepText.draw(window);
}
