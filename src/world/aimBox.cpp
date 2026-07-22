#include "aimBox.h"
#include "../entity/ShipPlayer.h"
#include "../entity/ShipEnemy.h"
#include "../entities/Missile.h"
#include "Nagv.h"
#include <cmath>
#include <SFML/Graphics.hpp>

bool AimBox::getOffScreenEdge(const sf::View& view, sf::Vector2f& edgePos, sf::Vector2f& dir, float paddingTarget) const {
    sf::Vector2f center = view.getCenter();
    sf::Vector2f size = view.getSize();
    sf::FloatRect viewBounds(sf::Vector2f(center.x - size.x / 2.f, center.y - size.y / 2.f), size);

    if (viewBounds.contains(targetPos)) {
        return false;
    }

    sf::Vector2f diff = targetPos - center;
    float len = std::sqrt(diff.x * diff.x + diff.y * diff.y);
    if (len != 0) {
        dir = diff / len;
    } else {
        dir = sf::Vector2f(0, -1);
    }

    float halfW = (size.x / 2.f) - paddingTarget;
    float halfH = (size.y / 2.f) - paddingTarget;

    if (halfW < 1.0f) halfW = 1.0f;
    if (halfH < 1.0f) halfH = 1.0f;

    float t_x = std::numeric_limits<float>::max();
    float t_y = std::numeric_limits<float>::max();

    if (dir.x != 0) t_x = std::abs(halfW / dir.x);
    if (dir.y != 0) t_y = std::abs(halfH / dir.y);

    float t = std::min(t_x, t_y);
    edgePos = center + dir * t;

    return true;
}

void EnemyAimBox::draw(sf::RenderWindow& window, float zoom,
                        const ShipPlayer& player, sf::Vector2f) {
    sf::View view = window.getView();
    sf::Vector2f edgePos, dir;

    float padding = 20.f * zoom;

    if (getOffScreenEdge(view, edgePos, dir, padding)) {
        sf::RectangleShape rect(sf::Vector2f(20.f * zoom, 10.f * zoom));
        rect.setOrigin(sf::Vector2f(10.f * zoom, 5.f * zoom));
        rect.setPosition(sf::Vector2f(edgePos));
        rect.setFillColor(sf::Color(255, 0, 0, static_cast<uint8_t>(255 * transparency)));
        rect.setRotation(sf::degrees(std::atan2(dir.y, dir.x) * 180.f / 3.14159265f));
        window.draw(rect);
    } else {
        float radius = 30.f * zoom;
        float thickness = 4.f * zoom;
        float length = 15.f * zoom;

        // 空心X框
        for (int i = 0; i < 4; ++i) {
            sf::RectangleShape rect(sf::Vector2f(length, thickness));
            rect.setOrigin(sf::Vector2f(0, thickness / 2.f));
            float angle = 45.f + i * 90.f;
            float radAngle = angle * 3.14159265f / 180.f;
            float innerGap = 15.f * zoom;
            sf::Vector2f startPos = targetPos + sf::Vector2f(std::cos(radAngle), std::sin(radAngle)) * innerGap;
            rect.setPosition(startPos);
            rect.setRotation(sf::degrees(angle));
            rect.setFillColor(sf::Color(255, 0, 0, static_cast<uint8_t>(255 * transparency)));
            window.draw(rect);
        }

        // 预瞄小白三角
        sf::Vector2f aimDir = perpPropUnitVector(player.getPosition(), player.getVelocity(), targetPos, targetVel, player.getBulletSpeed());
        if (aimDir.x != 0 || aimDir.y != 0) {
            float aimAngle = std::atan2(aimDir.y, aimDir.x);
            // --- 基于相对速度调整三角远近 [0.5×, 2×] ---
            sf::Vector2f dPos = targetPos - player.getPosition();
            float dist = std::sqrt(dPos.x * dPos.x + dPos.y * dPos.y);
            sf::Vector2f relVelV = targetVel - player.getVelocity();
            float closingSpeed = -(dPos.x * relVelV.x + dPos.y * relVelV.y) / dist;
            // 无量纲归一化：0=静止→1×, +∞=逼近→0.5×, -∞=远离→2×
            const float tRef = 1.0f;
            float normClose = closingSpeed * tRef / dist;
            float displayDist;
            if (normClose > 0.001f) {
                // 逼近：[1, 0.5)×dist
                displayDist = dist * (1.0f - 0.5f * normClose / (1.0f + std::abs(normClose)));
            } else if (normClose < -0.001f) {
                // 远离：(1, 2]×dist
                displayDist = dist * (1.0f + std::abs(normClose) / (1.0f + std::abs(normClose)));
            } else {
                // 静止：1×dist
                displayDist = dist;
            }
            sf::Vector2f triPos = displayDist * aimDir + player.getPosition();
            // ---
            sf::ConvexShape tri;
            tri.setPointCount(3);
            float triSize = 10.f * zoom;
            tri.setPoint(0, sf::Vector2f(triSize, 0.f));
            tri.setPoint(1, sf::Vector2f(-triSize, -triSize / (sqrt(3.f)/2.f)));
            tri.setPoint(2, sf::Vector2f(-triSize, triSize / (sqrt(3.f)/2.f)));

            tri.setOrigin(sf::Vector2f(0, 0));
            tri.setPosition(triPos);
            tri.setRotation(sf::degrees(aimAngle * 180.f / 3.14159265f));

            tri.setFillColor(sf::Color::Transparent);
            tri.setOutlineColor(sf::Color(255, 0, 0, static_cast<uint8_t>(255 * transparency)));
            tri.setOutlineThickness(2.f * zoom);
            window.draw(tri);
        }
    }
}

void MissileAimBox::draw(sf::RenderWindow& window, float zoom,
                          const ShipPlayer& player, sf::Vector2f) {
    sf::View view = window.getView();
    sf::Vector2f edgePos, dir;

    float padding = 20.f * zoom;

    if (getOffScreenEdge(view, edgePos, dir, padding)) {
        sf::RectangleShape rect(sf::Vector2f(15.f * zoom, 8.f * zoom));
        rect.setOrigin(sf::Vector2f(7.5f * zoom, 4.f * zoom));
        rect.setPosition(sf::Vector2f(edgePos));
        rect.setFillColor(sf::Color(255, 255, 0, static_cast<uint8_t>(255 * transparency)));
        rect.setRotation(sf::degrees(std::atan2(dir.y, dir.x) * 180.f / 3.14159265f));
        window.draw(rect);
    } else {
        float radius = 25.f * zoom;
        float thickness = 3.f * zoom;
        float length = 12.f * zoom;

        // 空心Y框
        float angles[3] = {90.f, 210.f, 330.f};
        for (int i = 0; i < 3; ++i) {
            sf::RectangleShape rect(sf::Vector2f(length, thickness));
            rect.setOrigin(sf::Vector2f(0, thickness / 2.f));
            float radAngle = angles[i] * 3.14159265f / 180.f;
            float innerGap = 10.f * zoom;
            sf::Vector2f startPos = targetPos + sf::Vector2f(std::cos(radAngle), std::sin(radAngle)) * innerGap;
            rect.setPosition(startPos);
            rect.setRotation(sf::degrees(angles[i]));
            rect.setFillColor(sf::Color(255, 255, 0, static_cast<uint8_t>(255 * transparency)));
            window.draw(rect);
        }

            sf::Vector2f aimDir = perpPropUnitVector(player.getPosition(), player.getVelocity(), targetPos, targetVel, player.getBulletSpeed());
        if (aimDir.x != 0 || aimDir.y != 0) {
            float aimAngle = std::atan2(aimDir.y, aimDir.x);
            // --- 基于相对速度调整三角远近 [0.5×, 2×] ---
            sf::Vector2f dPos = targetPos - player.getPosition();
            float dist = std::sqrt(dPos.x * dPos.x + dPos.y * dPos.y);
            sf::Vector2f relVelV = targetVel - player.getVelocity();
            float closingSpeed = -(dPos.x * relVelV.x + dPos.y * relVelV.y) / dist;
            const float tRef = 1.0f;
            float normClose = closingSpeed * tRef / dist;
            float displayDist;
            if (normClose > 0.001f) {
                displayDist = dist * (1.0f - 0.5f * normClose / (1.0f + std::abs(normClose)));
            } else if (normClose < -0.001f) {
                displayDist = dist * (1.0f + std::abs(normClose) / (1.0f + std::abs(normClose)));
            } else {
                displayDist = dist;
            }
            sf::Vector2f triPos = displayDist * aimDir + player.getPosition();
            // ---
            sf::ConvexShape tri;
            tri.setPointCount(3);
            float triSize = 5.f * zoom;
            tri.setPoint(0, sf::Vector2f(triSize, 0.f));
            tri.setPoint(1, sf::Vector2f(-triSize, -triSize / (sqrt(3.f)/2.f)));
            tri.setPoint(2, sf::Vector2f(-triSize, triSize / (sqrt(3.f)/2.f)));

            tri.setOrigin(sf::Vector2f(0, 0));
            tri.setPosition(triPos);
            tri.setRotation(sf::degrees(aimAngle * 180.f / 3.14159265f));

            tri.setFillColor(sf::Color::Transparent);
            tri.setOutlineColor(sf::Color(255, 255, 0, static_cast<uint8_t>(255 * transparency)));
            tri.setOutlineThickness(2.f * zoom);
            window.draw(tri);
        }
    }
}
void myMissileAimBox::draw(sf::RenderWindow& window, float zoom,
                            const ShipPlayer& player, sf::Vector2f) {
        sf::View view = window.getView();
    sf::Vector2f edgePos, dir;

    float padding = 20.f * zoom;

    if (getOffScreenEdge(view, edgePos, dir, padding)) {
        sf::RectangleShape rect(sf::Vector2f(20.f * zoom, 10.f * zoom));
        rect.setOrigin(sf::Vector2f(10.f * zoom, 5.f * zoom));
        rect.setPosition(sf::Vector2f(edgePos));
        rect.setFillColor(sf::Color(255, 0, 0, static_cast<uint8_t>(255 * transparency)));
        rect.setRotation(sf::degrees(std::atan2(dir.y, dir.x) * 180.f / 3.14159265f));
        window.draw(rect);
    } else {
        float radius = 30.f * zoom;
        float thickness = 4.f * zoom;
        float length = 15.f * zoom;

        // 空心Y框
        float angles[3] = {90.f, 210.f, 330.f};
        for (int i = 0; i < 3; ++i) {
            sf::RectangleShape rect(sf::Vector2f(length, thickness));
            rect.setOrigin(sf::Vector2f(0, thickness / 2.f));
            float radAngle = angles[i] * 3.14159265f / 180.f;
            float innerGap = 10.f * zoom;
            sf::Vector2f startPos = targetPos + sf::Vector2f(std::cos(radAngle), std::sin(radAngle)) * innerGap;
            rect.setPosition(startPos);
            rect.setRotation(sf::degrees(angles[i]));
            rect.setFillColor(sf::Color(255, 255, 0, static_cast<uint8_t>(255 * transparency)));
            window.draw(rect);
        }

    }
}

void myPos::draw(sf::RenderWindow& window, float zoom,
                  const ShipPlayer& player, sf::Vector2f mouseWorldPos) {
        sf::View view = window.getView();
    sf::Vector2f edgePos, dir;

        float padding = 20.f * zoom;
        float radius = 30.f * zoom;
        float thickness = 5.f * zoom;
        float length = 20.f * zoom;

        // 空心X框
        for (int i = 0; i < 4; ++i) {
            sf::RectangleShape rect(sf::Vector2f(length, thickness));
            rect.setOrigin(sf::Vector2f(0, thickness / 2.f));
            float angle = 45.f + i * 90.f;
            float radAngle = angle * 3.14159265f / 180.f;
            float innerGap = 15.f * zoom;
            sf::Vector2f startPos = targetPos + sf::Vector2f(std::cos(radAngle), std::sin(radAngle)) * innerGap;
            rect.setPosition(startPos);
            rect.setRotation(sf::degrees(angle));
            rect.setFillColor(sf::Color(51, 153, 255, static_cast<uint8_t>(255 * transparency)));
            window.draw(rect);
        }

        // 指向鼠标方向（世界坐标下的方向向量）
        sf::Vector2f toMouse = mouseWorldPos - targetPos;
        float toMouseLen = std::sqrt(toMouse.x * toMouse.x + toMouse.y * toMouse.y);
        if (toMouseLen > 0.001f) toMouse /= toMouseLen;
        else toMouse = {1.f, 0.f};

        sf::RectangleShape dirLine(sf::Vector2f(radius, thickness));
        dirLine.setOrigin(sf::Vector2f(0, thickness / 2.f));
        dirLine.setPosition(targetPos + 2.f * toMouse * radius);
        float mAngle = std::atan2(toMouse.y, toMouse.x) * 180.f / 3.14159265f;
        dirLine.setRotation(sf::degrees(mAngle));
        dirLine.setFillColor(sf::Color(51, 153, 255, static_cast<uint8_t>(255 * transparency)));
        window.draw(dirLine);

        // 船头指向
        if (zoom > 2.f) {
            float toPlayerAngle = player.getAngle();
            sf::Vector2f toPlayerDir(std::cos(toPlayerAngle * 3.14159265f / 180.f),
                                     std::sin(toPlayerAngle * 3.14159265f / 180.f));
            sf::RectangleShape toPlayerLine(sf::Vector2f(radius, thickness));
            toPlayerLine.setOrigin(sf::Vector2f(0, thickness / 2.f));
            toPlayerLine.setPosition(targetPos + toPlayerDir * radius);
            toPlayerLine.setRotation(sf::degrees(toPlayerAngle));
            toPlayerLine.setFillColor(sf::Color(51, 153, 255, static_cast<uint8_t>(255 * transparency)));
            window.draw(toPlayerLine);
        }
    }

// ============================================================
// LockIndicator — 锁定目标悬浮倒三角
// ============================================================

void LockIndicator::setTarget(sf::Vector2f pos) {
    m_targetPos = pos;
    m_active    = true;
}

void LockIndicator::clearTarget() {
    m_active = false;
}

void LockIndicator::update(float dt) {
    if (!m_active) return;
    m_bobTimer += dt;
}

void LockIndicator::draw(sf::RenderWindow& window, float zoom) {
    if (!m_active) return;

    float bobOffset = std::sin(m_bobTimer * 6.2832f * 2.f) * 5.f * zoom;  // 2Hz, ±5px
    float size      = 10.f * zoom;
    float thickness = 2.5f * zoom;
    float yBase     = m_targetPos.y - 35.f * zoom + bobOffset;
    float alpha     = 0.7f;
    sf::Color color(220, 220, 220, static_cast<uint8_t>(255 * alpha));

    // 倒三角 ▼: 尖端在下（靠近目标），开口在上
    // 左翼 (从左上到尖端)
    {
        float angle = -60.f;  // 左上到右下
        float len   = size;
        sf::RectangleShape line(sf::Vector2f(len, thickness));
        line.setOrigin(sf::Vector2f(0, thickness / 2.f));
        line.setPosition(sf::Vector2f(m_targetPos.x, yBase));
        line.setRotation(sf::degrees(angle));
        line.setFillColor(color);
        window.draw(line);
    }
    // 右翼 (从右上到尖端)
    {
        float angle = 60.f;   // 右上到左下
        float len   = size;
        sf::RectangleShape line(sf::Vector2f(len, thickness));
        line.setOrigin(sf::Vector2f(len, thickness / 2.f));
        line.setPosition(sf::Vector2f(m_targetPos.x, yBase));
        line.setRotation(sf::degrees(angle));
        line.setFillColor(color);
        window.draw(line);
    }
}

// 鼠标十字指示器（游戏内和菜单共用）
void MouseCrosshair::drawAt(sf::RenderWindow& window, float scale) {
        float thickness = 6.f * scale;
        float length    = 25.f * scale;
        float innerGap  = 15.f * scale;

        sf::Vector2f worldMousePos = window.mapPixelToCoords(sf::Mouse::getPosition(window));

        for (int i = 0; i < 4; ++i) {
            sf::RectangleShape rect(sf::Vector2f(length, thickness));
            rect.setOrigin(sf::Vector2f(0, thickness / 2.f));
            float angle = i * 90.f;
            float radAngle = angle * 3.14159265f / 180.f;
            sf::Vector2f startPos = worldMousePos + sf::Vector2f(std::cos(radAngle), std::sin(radAngle)) * innerGap;
            rect.setPosition(startPos);
            rect.setRotation(sf::degrees(angle));
            rect.setFillColor(sf::Color(51, 153, 255, static_cast<uint8_t>(255 * 0.5f)));
            window.draw(rect);
        }
    }