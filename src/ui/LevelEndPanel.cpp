#include "LevelEndPanel.h"
#include "Utility.h"
#include "layout/PauseLayout.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

// ============================================================
// 布局 / 配色常量（结算面板私有；改样式只动这里）
// ============================================================
namespace {
// ── 斜切（大胆：切掉大半屏）──
constexpr float kCutXFrac = 0.66f;  // 沿底边切长 = 窗口宽 × 此值
constexpr float kCutYFrac = 0.78f;  // 沿右边切长 = 窗口高 × 此值
constexpr float kLayerInset = 30.f; // 内层相对外层的内缩（形成分层描边）

// ── 飞入动画（双层速度差：底层快、上层慢）──
constexpr float kIntroSecondsOuter = 0.1f; // 外层（底层）
constexpr float kIntroSecondsInner = 0.4f; // 内层 + 文字

// ── Return to Menu 选项 ──
constexpr unsigned kReturnSize = 34;   // 与暂停选项同字号
constexpr float kReturnInset = 140.f;  // 斜边中点向内部偏移
constexpr float kReturnHitR = 120.f;   // 点击命中半径

// ── 文字层级（字号 + 间距 = 排版节奏）──
constexpr unsigned kTitleSize = 64; // 主标题
constexpr unsigned kTimeSize = 34;  // 用时
constexpr unsigned kGroupSize = 28; // 分组标题
constexpr unsigned kDataSize = 22;  // 数据行
constexpr float kTitleToTime = 92.f;
constexpr float kTimeToGroup = 96.f;
constexpr float kGroupToData = 46.f;
constexpr float kDataLineH = 30.f;
constexpr float kBodyToNextGrp = 34.f;

// ── 配色 ──
inline const sf::Color kWedgeOuter(40, 44, 52, 235);
inline const sf::Color kWedgeInner(66, 72, 82, 235);
inline const sf::Color kTitleWin(120, 255, 160, 255);
inline const sf::Color kTitleLose(255, 110, 110, 255);
inline const sf::Color kTimeCol(240, 240, 245, 255);
inline const sf::Color kGroupCol(120, 200, 255, 255);
inline const sf::Color kDataCol(200, 205, 215, 235);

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
    : m_returnText(getSharedFont(), "Return to Menu", kReturnSize)
{
    m_overlay.setFillColor(PauseLayout::OVERLAY);
    m_returnText.setFillColor(sf::Color(200, 210, 225, 220));

    m_wedgeOuter.setPointCount(4);
    m_wedgeOuter.setFillColor(kWedgeOuter);
    m_wedgeInner.setPointCount(4);
    m_wedgeInner.setFillColor(kWedgeInner);

    m_title.setCharacterSize(kTitleSize);
    m_time.setCharacterSize(kTimeSize);
    m_time.setColor(kTimeCol);
    m_playerTitle.setCharacterSize(kGroupSize);
    m_playerTitle.setColor(kGroupCol);
    m_playerBody.setCharacterSize(kDataSize);
    m_playerBody.setColor(kDataCol);
    m_enemyTitle.setCharacterSize(kGroupSize);
    m_enemyTitle.setColor(kGroupCol);
    m_enemyBody.setCharacterSize(kDataSize);
    m_enemyBody.setColor(kDataCol);
}

void LevelEndPanel::layoutForWindow(const sf::RenderWindow &window) {
    const sf::Vector2u ws = window.getSize();
    const float w = static_cast<float>(ws.x);
    const float h = static_cast<float>(ws.y);
    m_winSize = {w, h};

    // 全屏发灰遮罩（固定，不参与飞入）
    m_overlay.setSize({w, h});
    m_overlay.setPosition({0.f, 0.f});

    const float cutX = w * kCutXFrac;
    const float cutY = h * kCutYFrac;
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
    const float inset = kLayerInset;
    const float Wi = W - 2.f * inset;
    m_innerPts[0] = A + nIn * inset + dHat * inset;
    m_innerPts[1] = B + nIn * inset - dHat * inset;
    m_innerPts[2] = m_innerPts[1] + nIn * Wi;
    m_innerPts[3] = m_innerPts[0] + nIn * Wi;

    // 文字块：楔形内靠右下（dx/cutX + dy/cutY ≤ 1 保证落在三角形内），
    // 自上而下按层级排布，间距形成节奏。
    const float bx = w - cutX * 0.25f; // 文字整体稍向左
    m_titlePos = {bx, h - cutY * 0.55f};
    m_timePos = {bx, m_titlePos.y + kTitleToTime};
    m_playerTitlePos = {bx, m_timePos.y + kTimeToGroup};
    m_playerBodyPos = {bx, m_playerTitlePos.y + kGroupToData};
    m_enemyTitlePos = {bx, m_playerBodyPos.y + 4.f * kDataLineH + kBodyToNextGrp};
    m_enemyBodyPos = {bx, m_enemyTitlePos.y + kGroupToData};

    // 飞入方向：沿【斜边切向】——从 (w-cutX, h) 指向 (w, h-cutY)，
    // 面板从斜边一端的屏幕外沿该方向斜向滑入。
    const sf::Vector2f edge(cutX, -cutY);
    const float el = std::hypot(edge.x, edge.y);
    m_introDir =
        (el > 1e-6f) ? sf::Vector2f(edge.x / el, edge.y / el) : sf::Vector2f(0.70711f, -0.70711f);
    m_introDist = el * 1.15f; // 略大于斜边长，初始完全在屏外

    // Return to Menu：斜边中点向内部偏移，文字旋转到斜边角度（与暂停同款）
    const sf::Vector2f mid = (A + B) * 0.5f;
    m_returnPos = mid + nIn * kReturnInset;
    m_returnAngleDeg = std::atan2(dHat.y, dHat.x) * 180.f / 3.14159265f;
}

void LevelEndPanel::show(const Levels::LevelResult &result, bool playerLost) {
    m_active = true;
    m_introT = 0.f;
    m_introTInner = 0.f;

    m_title.setText(playerLost ? "MISSION FAILED" : "LEVEL COMPLETE");
    m_title.setColor(playerLost ? kTitleLose : kTitleWin);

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

float LevelEndPanel::introEase(float t) const {
    // easeOutCubic：起步快、收尾稳，符合"飞入"手感
    const float c = std::clamp(t, 0.f, 1.f);
    const float inv = 1.f - c;
    return 1.f - inv * inv * inv;
}

sf::Vector2f LevelEndPanel::introOffset(float t) const {
    // 未开始（进度 0）时偏移最大（屏外），结束时为 0
    return m_introDir * (m_introDist * (1.f - introEase(t)));
}

void LevelEndPanel::update(float dt) {
    if (!m_active)
        return;
    if (m_introT < 1.f)
        m_introT = std::min(1.f, m_introT + dt / kIntroSecondsOuter);
    if (m_introTInner < 1.f)
        m_introTInner = std::min(1.f, m_introTInner + dt / kIntroSecondsInner);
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
        const sf::FloatRect lb = m_returnText.getLocalBounds();
        m_returnText.setOrigin(lb.position + lb.size * 0.5f);
        m_returnText.setPosition(m_returnPos);
        m_returnText.setRotation(sf::degrees(m_returnAngleDeg));
        window.draw(m_returnText);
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
        if (d.x * d.x + d.y * d.y < kReturnHitR * kReturnHitR) {
            if (m_onReturnToMenu) m_onReturnToMenu();
        }
    }
}
