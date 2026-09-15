#include "LevelEndPanel.h"
#include "core/Constants.h"          // Const::PI
#include "UiMath.h"                  // ui::easeOutCubic
#include "layout/PauseLayout.h"
#include "layout/LevelEndLayout.h"   // 本页布局/配色（改样式只动那里）
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

using namespace LevelEndLayout;

namespace {
// 一方统计数据块（4 行）
std::string sideBody(const Levels::SideStats &s) {
    std::string out;
    out += "PLATES    " + std::to_string(s.plates.alive) + " / " + std::to_string(s.plates.total) +
           "\n";
    out += "MODULES   " + std::to_string(s.modules.aliveAll()) + " / " +
           std::to_string(s.modules.totalAll()) + "\n";
    out += "ROUNDS    " + std::to_string(s.roundsFired) + "\n";
    out += "MISSILES  " + std::to_string(s.missilesLaunched);
    return out;
}
} // namespace

LevelEndPanel::LevelEndPanel()
{
    m_overlay.setFillColor(PauseLayout::OVERLAY);
    m_returnText.setCharacterSize(RETURN_SIZE);
    m_returnText.setText("Return to Menu");
    m_returnText.setColor(RETURN_TEXT);

    m_wedgeOuter.setPointCount(4);
    m_wedgeOuter.setFillColor(WEDGE_OUTER);
    m_wedgeInner.setPointCount(4);
    m_wedgeInner.setFillColor(WEDGE_INNER);

    m_title.setCharacterSize(TITLE_SIZE);
    m_time.setCharacterSize(TIME_SIZE);
    m_time.setColor(TIME_TEXT);
    m_playerTitle.setCharacterSize(GROUP_SIZE);
    m_playerTitle.setColor(GROUP_TEXT);
    m_playerBody.setCharacterSize(DATA_SIZE);
    m_playerBody.setColor(DATA_TEXT);
    m_enemyTitle.setCharacterSize(GROUP_SIZE);
    m_enemyTitle.setColor(GROUP_TEXT);
    m_enemyBody.setCharacterSize(DATA_SIZE);
    m_enemyBody.setColor(DATA_TEXT);
}

void LevelEndPanel::layoutForWindow(const sf::RenderWindow &window) {
    const sf::Vector2u ws = window.getSize();
    const float w = static_cast<float>(ws.x);
    const float h = static_cast<float>(ws.y);
    m_winSize = {w, h};

    // 全屏发灰遮罩（固定，不参与飞入）
    m_overlay.setSize({w, h});
    m_overlay.setPosition({0.f, 0.f});

    const float cutX = w * CUT_X_FRAC;
    const float cutY = h * CUT_Y_FRAC;
    const sf::Vector2f corner(w, h);

    // ── 斜切 = 一个【矩形】滑进窗口，被窗口自然裁成三角形 ──
    // 矩形的长边 = 斜边 AB，沿法线 nIn 向楔形内部延伸并伸出屏幕外；
    // 屏幕裁切后可见部分即为原来的三角形。飞入时平移矩形 → 看得到矩形在飞。
    const sf::Vector2f A(w - cutX, h); // 斜边下端（贴底边）
    const sf::Vector2f B(w, h - cutY); // 斜边上端（贴右边）

    sf::Vector2f d(B - A);
    const float dl = std::hypot(d.x, d.y);
    const sf::Vector2f dHat = (dl > 1e-6f) ? d / dl : sf::Vector2f(1.f, 0.f);

    sf::Vector2f nIn(cutY, cutX); // 垂直斜边、指向内部(右下)
    const float nl = std::hypot(nIn.x, nIn.y);
    nIn = (nl > 1e-6f) ? nIn / nl : sf::Vector2f(0.f, 1.f);

    // 矩形宽 = 三角形高 × 余量（确保覆盖整个楔形并伸出屏幕外）
    const float triH = std::abs((corner - A).x * nIn.x + (corner - A).y * nIn.y);
    const float W = triH * 1.6f;

    m_outerPts[0] = A;
    m_outerPts[1] = B;
    m_outerPts[2] = B + nIn * W;
    m_outerPts[3] = A + nIn * W;

    // 内层：四周内缩（形成分层描边）
    const float inset = LAYER_INSET;
    const float Wi = W - 2.f * inset;
    m_innerPts[0] = A + nIn * inset + dHat * inset;
    m_innerPts[1] = B + nIn * inset - dHat * inset;
    m_innerPts[2] = m_innerPts[1] + nIn * Wi;
    m_innerPts[3] = m_innerPts[0] + nIn * Wi;

    // 文字块：楔形内靠右下（dx/cutX + dy/cutY ≤ 1 保证落在三角形内）
    const float bx = w - cutX * 0.37f;
    m_titlePos = {bx, h - cutY * 0.61f};
    m_timePos = {bx, m_titlePos.y + TITLE_TO_TIME};
    m_playerTitlePos = {bx, m_timePos.y + TIME_TO_GROUP};
    m_playerBodyPos = {bx, m_playerTitlePos.y + GROUP_TO_DATA};
    m_enemyTitlePos = {bx, m_playerBodyPos.y + 4.f * DATA_LINE_H + BODY_TO_NEXT_GRP};
    m_enemyBodyPos = {bx, m_enemyTitlePos.y + GROUP_TO_DATA};

    // 飞入方向：沿【斜边切向】——从 (w-cutX, h) 指向 (w, h-cutY)，
    // 面板从斜边一端的屏幕外沿该方向斜向滑入。
    const sf::Vector2f edge(cutX, -cutY);
    const float el = std::hypot(edge.x, edge.y);
    m_introDir =
        (el > 1e-6f) ? sf::Vector2f(edge.x / el, edge.y / el) : sf::Vector2f(0.70711f, -0.70711f);
    m_introDist = el * 1.15f; // 略大于斜边长，初始完全在屏外

    // Return to Menu：斜边中点向内部偏移，文字旋转到斜边角度（与暂停同款）
    const sf::Vector2f mid = (A + B) * 0.5f;
    m_returnPos = mid + nIn * RETURN_INSET;
    m_returnAngleDeg = std::atan2(dHat.y, dHat.x) * 180.f / Const::PI;
}

void LevelEndPanel::show(const Levels::LevelResult &result, bool playerLost) {
    m_active = true;
    m_introT = 0.f;
    m_introTInner = 0.f;

    m_title.setText(playerLost ? "MISSION FAILED" : "LEVEL COMPLETE");
    m_title.setColor(playerLost ? TITLE_LOSE : TITLE_WIN);

    // 用时 mm:ss.d
    const int tenths = static_cast<int>(result.elapsed_s * 10.f + 0.5f);
    char buf[32];
    std::snprintf(buf, sizeof(buf), "TIME   %02d:%02d.%d", tenths / 600, (tenths / 10) % 60,
                  tenths % 10);
    m_time.setText(buf);

    m_playerTitle.setText("PLAYER");
    m_playerBody.setText(sideBody(result.player));
    m_enemyTitle.setText("ENEMY");
    m_enemyBody.setText(sideBody(result.enemy));
}

sf::Vector2f LevelEndPanel::introOffset(float t) const {
    // easeOutCubic：起步快、收尾稳；进度 0 时偏移最大（屏外），1 时为 0
    return m_introDir * (m_introDist * (1.f - ui::easeOutCubic(t)));
}

void LevelEndPanel::update(float dt) {
    if (!m_active)
        return;
    if (m_introT < 1.f)
        m_introT = std::min(1.f, m_introT + dt / INTRO_SECONDS_OUTER);
    if (m_introTInner < 1.f)
        m_introTInner = std::min(1.f, m_introTInner + dt / INTRO_SECONDS_INNER);
}

void LevelEndPanel::render(sf::RenderWindow &window) {
    if (!m_active)
        return;

    // 全屏发灰遮罩（固定，不随面板飞入）
    window.draw(m_overlay);

    const sf::View saved = window.getView();

    // 外层（底层）：更快飞入
    {
        const sf::Vector2f off = introOffset(m_introT);
        sf::View v = saved;
        v.setCenter(saved.getCenter() - off);
        window.setView(v);
        for (int i = 0; i < 4; ++i)
            m_wedgeOuter.setPoint(i, m_outerPts[i]);
        window.draw(m_wedgeOuter);
    }

    // 内层 + 文字：慢一拍飞入（形成层次感）
    {
        const sf::Vector2f off = introOffset(m_introTInner);
        sf::View v = saved;
        v.setCenter(saved.getCenter() - off);
        window.setView(v);

        for (int i = 0; i < 4; ++i)
            m_wedgeInner.setPoint(i, m_innerPts[i]);
        window.draw(m_wedgeInner);

        m_title.setPosition(m_titlePos);
        m_title.draw(window);
        m_time.setPosition(m_timePos);
        m_time.draw(window);
        m_playerTitle.setPosition(m_playerTitlePos);
        m_playerTitle.draw(window);
        m_playerBody.setPosition(m_playerBodyPos);
        m_playerBody.draw(window);
        m_enemyTitle.setPosition(m_enemyTitlePos);
        m_enemyTitle.draw(window);
        m_enemyBody.setPosition(m_enemyBodyPos);
        m_enemyBody.draw(window);

        // Return to Menu（斜切文字，居中 + 旋转，与暂停同款）
        m_returnText.setCentered(m_returnPos);
        m_returnText.setRotation(m_returnAngleDeg);
        m_returnText.draw(window);
    }

    window.setView(saved);
}

// ============================================================
// 事件（定格后由 PlayingState 转发；点击 Return to Menu 触发回调）
// ============================================================

void LevelEndPanel::handleEvent(const sf::Event& event, const sf::RenderWindow& window) {
    (void)window;
    if (!m_active) return;

    if (const auto* mb = event.getIf<sf::Event::MouseButtonPressed>()) {
        if (mb->button != sf::Mouse::Button::Left) return;
        const sf::Vector2f p(static_cast<float>(mb->position.x),
                             static_cast<float>(mb->position.y));
        const sf::Vector2f d = p - m_returnPos;
        if (d.x * d.x + d.y * d.y < RETURN_HIT_R * RETURN_HIT_R) {
            if (m_onReturnToMenu) m_onReturnToMenu();
        }
    }
}
