#include "PlayingRenderer.h"
#include "Camera.h"
#include "HitCamera.h"
#include "HitFlash.h"
#include "NuclearExplosion.h"
#include "ShipRenderer.h"
#include "core/Palette.h"
#include "ui/UiTheme.h"
#include "ui/layout/DefaultLayout.h"
#include "ui/outputFormat.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>

namespace {

// 观察镜头取景裕量：方形视野边长 = 目标舰体本地全长 × 该值（越大，船在画面里越小）。
constexpr float kHitCamFitMargin = 1.8f;

// 核爆强光造成的观察镜头失控：强度倍率、最大抖动（画面像素）。
constexpr float kHitCamOverloadGain = 1.8f;
constexpr float kHitCamShakeMaxPx = 8.f;

bool overlaps(const sf::FloatRect& a, const sf::FloatRect& b) {
    return a.position.x + a.size.x >= b.position.x &&
           a.position.x <= b.position.x + b.size.x &&
           a.position.y + a.size.y >= b.position.y &&
           a.position.y <= b.position.y + b.size.y;
}

// 舰体本地系包围盒的最长边：随舰船旋转不变，取景不会因姿态变换而忽大忽小。
float localShipExtent(const ArmorSystem& armor) {
    float minX = std::numeric_limits<float>::max();
    float minY = std::numeric_limits<float>::max();
    float maxX = std::numeric_limits<float>::lowest();
    float maxY = std::numeric_limits<float>::lowest();
    bool any = false;
    for (const ArmorPlate& plate : armor.GetPlates()) {
        for (const sf::Vector2f& point : {plate.localA, plate.localB}) {
            minX = std::min(minX, point.x);
            minY = std::min(minY, point.y);
            maxX = std::max(maxX, point.x);
            maxY = std::max(maxY, point.y);
            any = true;
        }
    }
    return any ? std::max(maxX - minX, maxY - minY) : 0.f;
}

// 把目标比例尺长度吸附到 1/2/5 × 10ⁿ 米，保持尺长为整数读数且长度接近目标像素。
float niceScaleMeters(float wantedMeters) {
    if (!(wantedMeters > 0.f) || !std::isfinite(wantedMeters)) return 0.f;
    const float exponent = std::floor(std::log10(wantedMeters));
    const float base = std::pow(10.f, exponent);
    const float scaled = wantedMeters / base;
    const float nice = (scaled >= 7.f) ? 10.f
                      : (scaled >= 3.5f) ? 5.f
                      : (scaled >= 1.5f) ? 2.f : 1.f;
    return nice * base;
}

float random01(std::uint32_t& state) {
    state = state * 1664525u + 1013904223u;
    return static_cast<float>(state >> 8) * (1.f / 16777216.f);
}

void appendRect(sf::VertexArray& va, float x, float y, float w, float h, sf::Color color) {
    const sf::Vector2f p0{x, y}, p1{x + w, y}, p2{x, y + h}, p3{x + w, y + h};
    va.append(sf::Vertex{p0, color});
    va.append(sf::Vertex{p1, color});
    va.append(sf::Vertex{p3, color});
    va.append(sf::Vertex{p0, color});
    va.append(sf::Vertex{p3, color});
    va.append(sf::Vertex{p2, color});
}

// 只画在观察镜头的 RT 上：暗行丢失、彩色雪花、横向撕裂线，像被强光打崩的传感器。
void drawHitCameraGlitch(sf::RenderTarget& target, float strength, std::uint32_t rngState) {
    if (strength <= 0.01f) return;
    const float s = std::clamp(strength, 0.f, 1.f);
    const float width  = static_cast<float>(target.getSize().x);
    const float height = static_cast<float>(target.getSize().y);

    sf::View pixelView(sf::FloatRect({0.f, 0.f}, {width, height}));
    pixelView.setCenter({width * 0.5f, height * 0.5f});
    pixelView.setViewport(sf::FloatRect({0.f, 0.f}, {1.f, 1.f}));
    target.setView(pixelView);

    sf::VertexArray drops(sf::PrimitiveType::Triangles);
    const int dropCount = 2 + static_cast<int>(6.f * s);
    for (int i = 0; i < dropCount; ++i) {
        const float y = random01(rngState) * height;
        const float h = 1.f + random01(rngState) * random01(rngState) * (3.f + 10.f * s);
        const float x = random01(rngState) * width * 0.55f;
        const std::uint8_t a = static_cast<std::uint8_t>(
            (55.f + 115.f * s) * (0.4f + 0.6f * random01(rngState)));
        appendRect(drops, x, y, width - x, h, sf::Color(2, 5, 10, a));
    }
    target.draw(drops);

    sf::VertexArray noise(sf::PrimitiveType::Triangles);
    const int dashCount = 18 + static_cast<int>(115.f * s);
    for (int i = 0; i < dashCount; ++i) {
        const float x = random01(rngState) * width;
        const float y = random01(rngState) * height;
        const float w = std::min(1.f + random01(rngState) * random01(rngState)
                                      * (12.f + 30.f * s), width - x);
        const float h = 1.f + (random01(rngState) < 0.25f ? 1.f : 0.f);
        const float pick = random01(rngState);
        sf::Color color = (pick < 0.68f) ? sf::Color(235, 250, 255)
                        : (pick < 0.88f) ? sf::Color(150, 232, 255)
                                         : sf::Color(255, 175, 235);
        color.a = static_cast<std::uint8_t>(
            std::clamp((40.f + 170.f * s) * (0.35f + 0.65f * random01(rngState)), 0.f, 255.f));
        appendRect(noise, x, y, w, h, color);
    }
    const int streakCount = 2 + static_cast<int>(5.f * s);
    for (int i = 0; i < streakCount; ++i) {
        const float y = random01(rngState) * height;
        const float x = random01(rngState) * width * 0.3f;
        const float h = 1.f + (random01(rngState) < 0.25f ? 1.f : 0.f);
        sf::Color color = (random01(rngState) < 0.6f) ? sf::Color(220, 248, 255)
                                                     : sf::Color(135, 225, 255);
        color.a = static_cast<std::uint8_t>((35.f + 115.f * s) * random01(rngState));
        appendRect(noise, x, y, width - x, h, color);
    }
    sf::RenderStates additive;
    additive.blendMode = sf::BlendAdd;
    target.draw(noise, additive);
}

} // namespace

void PlayingRenderer::drawHitCamera(sf::RenderWindow& window, const BattleWorld& world,
                                    const RenderSystems& fx) {
    const ArmorSystem* target = HitCameraSystem::getInstance().target();
    if (!target || !world.player) return;

    // 状态由物理事件写入；这里只按目标当前装甲位置取景，不保留实体指针副本。
    bool aliveInWorld = false;
    for (const ShipEnemy& enemy : world.enemies) {
        if (&enemy.armor == target) {
            aliveInWorld = true;
            break;
        }
    }
    if (!aliveInWorld) return;

    using namespace HitCameraLayout;
    const sf::Vector2f winSize(static_cast<float>(window.getSize().x),
                               static_cast<float>(window.getSize().y));
    const float mapCardW = minimapRadius() * 2.f + MinimapLayout::CARD_PAD * 2.f;
    const sf::Vector2f cardPos(
        winSize.x - MinimapLayout::RIGHT_MARGIN - mapCardW - GAP_TO_MINIMAP - CARD_W,
        MinimapLayout::CARD_TOP);
    if (cardPos.x < 0.f) return;
    const sf::FloatRect card(cardPos, {CARD_W, CARD_H});
    const sf::FloatRect feed(
        {card.position.x + HUDLayout::PANEL_PAD,
         card.position.y + HUDLayout::PANEL_HEADER_H + HUDLayout::PANEL_PAD},
        {FEED_W, FEED_H});

    const sf::Vector2u feedPixels(static_cast<unsigned>(FEED_W),
                                  static_cast<unsigned>(FEED_H));
    if (m_hitCamRT.getSize() != feedPixels && !m_hitCamRT.resize(feedPixels)) return;
    m_hitCamRT.setSmooth(true);

    const sf::Vector2f center = target->GetCenterOfMassWorld();
    const float viewExtent = localShipExtent(*target) * kHitCamFitMargin;
    if (!(viewExtent > 1e-3f)) return;
    sf::View view(sf::FloatRect({0.f, 0.f}, {FEED_W, FEED_H}));
    view.setSize({viewExtent, viewExtent});
    view.setCenter(center);

    const sf::FloatRect baseVisible{{center.x - viewExtent * 0.5f, center.y - viewExtent * 0.5f},
                                    {viewExtent, viewExtent}};
    const float overload = NuclearExplosionSystem::getInstance().sensorOverload(baseVisible);
    const float glitch = std::clamp(overload * kHitCamOverloadGain, 0.f, 1.f);
    std::uint32_t rngState = 0;
    if (glitch > 0.01f) {
        ++m_hitCamFxFrame;
        rngState = m_hitCamFxFrame * 0x9e3779b9u ^ 0xa341316cu;
        const float worldPerPx = viewExtent / FEED_H;
        const sf::Vector2f shake{
            (random01(rngState) * 2.f - 1.f) * kHitCamShakeMaxPx * glitch * worldPerPx,
            (random01(rngState) * 2.f - 1.f) * kHitCamShakeMaxPx * glitch * worldPerPx};
        view.setCenter(center + shake);
    }
    const sf::Vector2f viewCenter = view.getCenter();
    const sf::FloatRect visible{{viewCenter.x - viewExtent * 0.5f, viewCenter.y - viewExtent * 0.5f},
                                {viewExtent, viewExtent}};

    m_hitCamRT.setView(view);
    // 镜头画面必须是不透光黑底：真实摄像头不会透出身后的世界。
    m_hitCamRT.clear(sf::Color(0, 0, 0, 255));

    drawViewfinderScene(m_hitCamRT, world, fx, visible);
    drawHitCameraGlitch(m_hitCamRT, glitch, rngState);
    m_hitCamRT.display();

    UiTheme::drawPanel(window, card, HUDLayout::PANEL_FILL, HUDLayout::PANEL_LINE, 1.f);
    m_hitCamTitle.setText("HIT CAM");
    m_hitCamTitle.setCharacterSize(HUDLayout::PANEL_TITLE_FONT);
    m_hitCamTitle.setLetterSpacing(HUDLayout::PANEL_TITLE_TRACK);
    m_hitCamTitle.setColor(Palette::alpha(Palette::WHITE, Palette::A_LABEL));
    m_hitCamTitle.setLeftCentered({card.position.x + HUDLayout::PANEL_PAD,
                                   card.position.y + HUDLayout::PANEL_HEADER_H * 0.5f});
    m_hitCamTitle.draw(window);
    UiTheme::drawHLine(window, card.position.x + HUDLayout::PANEL_PAD,
                       card.position.x + card.size.x - HUDLayout::PANEL_PAD,
                       card.position.y + HUDLayout::PANEL_HEADER_H - 1.f,
                       HUDLayout::PANEL_RULE, 1.f);

    sf::Sprite picture(m_hitCamRT.getTexture());
    picture.setPosition(feed.position);
    picture.setScale({feed.size.x / static_cast<float>(feedPixels.x),
                      feed.size.y / static_cast<float>(feedPixels.y)});
    window.draw(picture);

    drawViewfinderOsd(window, feed, viewExtent, center, world);
}

void PlayingRenderer::drawViewfinderOsd(sf::RenderWindow& window, const sf::FloatRect& feed,
                                        float viewExtent, const sf::Vector2f& measuredCenter,
                                        const BattleWorld& world) {
    if (!world.player || !(viewExtent > 0.f) || feed.size.x <= 0.f || feed.size.y <= 0.f)
        return;

    // 固定 OSD：画在花屏/抖动之后，读数保持稳定，不随画面一起撕裂。
    using namespace HitCameraLayout;
    const float feedH = feed.size.y;
    const sf::Vector2f feedOrigin = feed.position;
    const float scaleBarMeters = niceScaleMeters(
        SCALE_BAR_TARGET_PX * viewExtent / feedH);
    const float scaleBarPx = scaleBarMeters * feedH / viewExtent;
    const float osdInsetX = OSD_MARGIN + 13.f;   // 让开左下/左上角取景括号
    const float barX = feedOrigin.x + osdInsetX;
    const float barY = feedOrigin.y + feedH - OSD_MARGIN;

    // 追踪画面标记：四角取景括号 + 中心细十字，不参与花屏/抖动。
    sf::VertexArray trackerLines(sf::PrimitiveType::Lines);
    const auto addTrackerLine = [&](float x0, float y0, float x1, float y1, sf::Color c) {
        trackerLines.append(sf::Vertex{{x0, y0}, c});
        trackerLines.append(sf::Vertex{{x1, y1}, c});
    };
    const sf::Color bracketColor = Palette::alpha(Palette::WHITE, Palette::A_TRACE);
    const float left = feedOrigin.x + 6.f;
    const float top = feedOrigin.y + 6.f;
    const float right = feedOrigin.x + feed.size.x - 6.f;
    const float bottom = feedOrigin.y + feedH - 6.f;
    const float run = 10.f;
    addTrackerLine(left, top, left + run, top, bracketColor);
    addTrackerLine(left, top, left, top + run, bracketColor);
    addTrackerLine(right, top, right - run, top, bracketColor);
    addTrackerLine(right, top, right, top + run, bracketColor);
    addTrackerLine(left, bottom, left + run, bottom, bracketColor);
    addTrackerLine(left, bottom, left, bottom - run, bracketColor);
    addTrackerLine(right, bottom, right - run, bottom, bracketColor);
    addTrackerLine(right, bottom, right, bottom - run, bracketColor);
    const float cx = feedOrigin.x + feed.size.x * 0.5f;
    const float cy = feedOrigin.y + feedH * 0.5f;
    const float gap = 4.f, arm = 7.f;
    const sf::Color crossColor = Palette::alpha(Palette::WHITE, Palette::A_LABEL);
    addTrackerLine(cx - gap - arm, cy, cx - gap, cy, crossColor);
    addTrackerLine(cx + gap, cy, cx + gap + arm, cy, crossColor);
    addTrackerLine(cx, cy - gap - arm, cx, cy - gap, crossColor);
    addTrackerLine(cx, cy + gap, cx, cy + gap + arm, crossColor);
    window.draw(trackerLines);

    m_hitCamDistanceText.setText("DIST  " + outputFormat::numFormat(
        std::hypot(measuredCenter.x - world.player->getPosition().x,
                   measuredCenter.y - world.player->getPosition().y),
        "m", outputFormat::Style::Prefix, 4));
    m_hitCamDistanceText.setCharacterSize(OSD_FONT);
    m_hitCamDistanceText.setColor(Palette::alpha(Palette::WHITE, Palette::A_LABEL));
    m_hitCamDistanceText.setLeftCentered({feedOrigin.x + osdInsetX,
                                          feedOrigin.y + OSD_MARGIN + 4.f});
    {
        const sf::FloatRect tb = m_hitCamDistanceText.getLocalBounds();
        sf::RectangleShape backing({tb.size.x + 8.f, 18.f});
        backing.setPosition({feedOrigin.x + osdInsetX - 4.f,
                             feedOrigin.y + OSD_MARGIN - 4.f});
        backing.setFillColor(Palette::alpha(HUDLayout::PANEL_FILL, 170));
        window.draw(backing);
    }

    m_hitCamScaleText.setText(outputFormat::numFormat(
        scaleBarMeters, "m", outputFormat::Style::Prefix, 4));
    m_hitCamScaleText.setCharacterSize(OSD_FONT);
    m_hitCamScaleText.setColor(Palette::alpha(Palette::WHITE, Palette::A_LABEL));
    m_hitCamScaleText.setCentered({barX + scaleBarPx * 0.5f, barY - 10.f});
    {
        const sf::FloatRect tb = m_hitCamScaleText.getLocalBounds();
        sf::RectangleShape backing({std::max(scaleBarPx + 8.f, tb.size.x + 12.f), 29.f});
        backing.setPosition({barX - 4.f, barY - 25.f});
        backing.setFillColor(Palette::alpha(HUDLayout::PANEL_FILL, 170));
        window.draw(backing);
    }

    const std::uint8_t osdA = Palette::A_LABEL;
    sf::VertexArray scaleLines(sf::PrimitiveType::Lines);
    const auto addLine = [&](float x0, float y0, float x1, float y1, sf::Color c) {
        scaleLines.append(sf::Vertex{{x0, y0}, c});
        scaleLines.append(sf::Vertex{{x1, y1}, c});
    };
    scaleLines.clear();
    const sf::Color osdColor = Palette::alpha(Palette::WHITE, osdA);
    addLine(barX, barY, barX + scaleBarPx, barY, osdColor);
    addLine(barX, barY - 4.f, barX, barY + 4.f, osdColor);
    addLine(barX + scaleBarPx, barY - 4.f, barX + scaleBarPx, barY + 4.f, osdColor);
    window.draw(scaleLines);
    m_hitCamDistanceText.draw(window);
    m_hitCamScaleText.draw(window);
}

void PlayingRenderer::drawViewfinderScene(sf::RenderTarget& target, const BattleWorld& world,
                                          const RenderSystems& fx,
                                          const sf::FloatRect& visible) {
    std::vector<BarrelRenderInfo> barrels;
    if (overlaps(world.player->getBounds(), visible)) {
        world.player->collectBarrels(barrels);
        ShipRenderer::draw(target, world.player->armor, {}, {}, barrels,
                           world.player->isWreck());
    }
    for (const ShipEnemy& enemy : world.enemies) {
        if (!overlaps(enemy.getBounds(), visible)) continue;
        barrels.clear();
        enemy.collectBarrels(barrels);
        ShipRenderer::draw(target, enemy.armor, {}, {}, barrels, enemy.isWreck());
    }

    // 核爆辐射烧蚀：主视图绘制后已清空本帧批次，小窗必须按这份取景重新取数再画。
    NuclearExplosionSystem::getInstance().addAblation(world, fx.impingement);
    fx.impingement.draw(target);
    fx.impingement.clear();

    m_hitCamBloom.clear();
    for (const Bullet& bullet : world.bullets)
        bullet.addBloom(m_hitCamBloom, visible);
    for (const Bullet& fragment : world.fragments)
        fragment.addBloom(m_hitCamBloom, visible);
    m_hitCamBloom.drawBatched(target);
    m_hitCamBloom.clear();

    fx.hitFlashes.draw(target);
    NuclearExplosionSystem::getInstance().draw(target);
}

void PlayingRenderer::drawRemoteScope(sf::RenderWindow& window, const Camera& camera,
                                      const BattleWorld& world, const RenderSystems& fx) {
    using namespace MinimapLayout;
    const sf::Vector2f winSize(static_cast<float>(window.getSize().x),
                               static_cast<float>(window.getSize().y));
    if (winSize.x <= 0.f || winSize.y <= 0.f || !world.player) return;

    const float curR = minimapRadius();
    const sf::Vector2f c = minimapCenter(winSize);
    const sf::FloatRect card(
        {winSize.x - RIGHT_MARGIN - (curR * 2.f + CARD_PAD * 2.f), CARD_TOP},
        {curR * 2.f + CARD_PAD * 2.f, CARD_HEADER + CARD_PAD * 2.f + curR * 2.f});

    const unsigned sidePx = static_cast<unsigned>(
        std::max(1.f, std::round(curR * 2.f)));
    const sf::Vector2u pixels(sidePx, sidePx);
    if (m_remoteScopeRT.getSize() != pixels && !m_remoteScopeRT.resize(pixels)) return;
    m_remoteScopeRT.setSmooth(true);

    const sf::Vector2f mainSize = camera.worldView().getSize();
    const float magnif = remoteScopeMagnification(camera.zoom());
    const sf::Vector2f remoteSize = remoteScopeWorldSize(mainSize, camera.zoom());
    if (!(remoteSize.x > 0.f) || !(remoteSize.y > 0.f)) return;
    const sf::Vector2f center = fx.mouseWorld;
    const sf::FloatRect baseVisible(
        {center.x - remoteSize.x * 0.5f, center.y - remoteSize.y * 0.5f}, remoteSize);
    const float overload = NuclearExplosionSystem::getInstance().sensorOverload(baseVisible);
    const float glitch = std::clamp(overload * kHitCamOverloadGain, 0.f, 1.f);
    std::uint32_t rngState = 0;
    sf::Vector2f viewCenter = center;
    if (glitch > 0.01f) {
        ++m_hitCamFxFrame;
        rngState = m_hitCamFxFrame * 0x9e3779b9u ^ 0xa341316cu;
        const float worldPerPx = remoteSize.x / static_cast<float>(sidePx);
        viewCenter += sf::Vector2f{
            (random01(rngState) * 2.f - 1.f) * kHitCamShakeMaxPx * glitch * worldPerPx,
            (random01(rngState) * 2.f - 1.f) * kHitCamShakeMaxPx * glitch * worldPerPx};
    }
    const sf::FloatRect visible(
        {viewCenter.x - remoteSize.x * 0.5f, viewCenter.y - remoteSize.y * 0.5f}, remoteSize);
    sf::View view(visible);
    view.setViewport(sf::FloatRect({0.f, 0.f}, {1.f, 1.f}));

    m_remoteScopeRT.setView(view);
    m_remoteScopeRT.clear(sf::Color(0, 0, 0, 255));
    drawViewfinderScene(m_remoteScopeRT, world, fx, visible);
    // 框内导弹拖尾：复用主视图本帧已构建的顶点批次，由离屏纹理裁出取景范围。
    if (m_missileTrails.getVertexCount() > 0 || m_missileWideTrails.getVertexCount() > 0) {
        sf::View relView = view;
        relView.setCenter(view.getCenter() - world.player->getPosition());
        m_remoteScopeRT.setView(relView);
        if (m_missileWideTrails.getVertexCount() > 0) m_remoteScopeRT.draw(m_missileWideTrails);
        if (m_missileTrails.getVertexCount() > 0) m_remoteScopeRT.draw(m_missileTrails);
        m_remoteScopeRT.setView(view);
    }
    // 遥感画面内复用同一套敌舰角标；舰体包围盒进入取景框就画，不画屏外箭头。
    // 角标/提前量的像素常量按未放大的地图基准尺寸换算：小地图双击放大后
    // RT 像素数也变为 2 倍，标记得按同一倍率放大，否则提前量触发范围相对画面缩水。
    const float scopeZoom = remoteSize.x / (MinimapLayout::R * 2.f);
    for (const ShipEnemy& enemy : world.enemies) {
        if (enemy.isWreck() || !overlaps(enemy.getBounds(), visible)) continue;
        m_enemyAimBox.drawFor(m_remoteScopeRT, scopeZoom, *world.player, enemy,
                              fx.mouseWorld, /*forceInView*/ true);
    }
    drawHitCameraGlitch(m_remoteScopeRT, glitch, rngState);
    m_remoteScopeRT.display();

    UiTheme::drawPanel(window, card, HUDLayout::PANEL_FILL, HUDLayout::PANEL_LINE, 1.f);
    m_minimapTitle.setText("SENSOR");
    m_minimapTitle.setCharacterSize(HUDLayout::PANEL_TITLE_FONT);
    m_minimapTitle.setLetterSpacing(HUDLayout::PANEL_TITLE_TRACK);
    m_minimapTitle.setColor(Palette::alpha(Palette::WHITE, Palette::A_LABEL));
    m_minimapTitle.setLeftCentered({card.position.x + CARD_PAD,
                                    card.position.y + CARD_HEADER * 0.5f});
    m_minimapTitle.draw(window);
    UiTheme::drawHLine(window, card.position.x + CARD_PAD,
                       card.position.x + card.size.x - CARD_PAD,
                       card.position.y + CARD_HEADER - 1.f,
                       HUDLayout::PANEL_RULE, 1.f);

    char zoomText[16];
    std::snprintf(zoomText, sizeof(zoomText), "%.1fx", static_cast<double>(magnif));
    m_minimapModeText.setText(zoomText);
    m_minimapModeText.setCharacterSize(SCALE_TEXT_SIZE);
    m_minimapModeText.setColor(RING_TEXT);
    const float modeW = m_minimapModeText.getLocalBounds().size.x;
    m_minimapModeText.setLeftCentered(
        {card.position.x + card.size.x - CARD_PAD - modeW,
         card.position.y + CARD_HEADER * 0.5f});
    m_minimapModeText.draw(window);

    sf::Sprite picture(m_remoteScopeRT.getTexture());
    const sf::FloatRect feed({c.x - curR, c.y - curR}, {curR * 2.f, curR * 2.f});
    picture.setPosition(feed.position);
    picture.setScale({curR * 2.f / static_cast<float>(sidePx),
                      curR * 2.f / static_cast<float>(sidePx)});
    window.draw(picture);

    drawViewfinderOsd(window, feed, remoteSize.x, center, world);

    // 遥感时玩家注意力就在这块画面里：把武器读数固定在左上角 DIST 下方，不再跟随回中的物理鼠标。
    m_crosshairReadout.drawAt(window, fx.snap,
                             {feed.position.x + HitCameraLayout::OSD_MARGIN + 13.f,
                              feed.position.y + HitCameraLayout::OSD_MARGIN
                                  + HUDLayout::PANEL_HEADER_H});
}
