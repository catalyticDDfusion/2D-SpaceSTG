#include "Icon.h"
#include <algorithm>
#include <array>

namespace UiIcon {
namespace {

// 兜底符号：空心正方形（未登记的名字一律画它）
class SquareDrawer final : public IconDrawer {
public:
    void draw(sf::RenderTarget& target, const IconStyle& style) const override {
        const float half      = style.size * 0.5f;
        const float thickness = std::max(1.5f, style.size * 0.08f);

        sf::RectangleShape box({style.size, style.size});
        box.setPosition({style.center.x - half, style.center.y - half});
        box.setFillColor(sf::Color::Transparent);
        box.setOutlineThickness(thickness);
        box.setOutlineColor(style.color);
        target.draw(box);
    }
};

// ── 示范符号：锁 ──
class LockDrawer final : public IconDrawer {
public:
    void draw(sf::RenderTarget& target, const IconStyle& style) const override {
        const float s    = style.size;
        const float cx   = style.center.x;
        const float cy   = style.center.y;
        const bool  open = style.type != 0;

        const float bodyW   = s * 0.66f;
        const float bodyH   = s * 0.45f;
        const float bodyTop = cy + s * 0.05f;

        const float ringR = s * 0.20f;
        const float ringT = std::max(1.5f, s * 0.06f);

        // 锁环：先画，锁体后画压住它的下半圈（上锁态）
        sf::CircleShape ring(ringR);
        ring.setOrigin({ringR, ringR});
        ring.setPosition({cx + (open ? s * 0.14f : 0.f),
                          bodyTop - (open ? s * 0.30f : s * 0.02f)});
        ring.setFillColor(sf::Color::Transparent);
        ring.setOutlineThickness(ringT);
        ring.setOutlineColor(style.color);
        target.draw(ring);

        // 锁体：实心矩形
        sf::RectangleShape body({bodyW, bodyH});
        body.setPosition({cx - bodyW * 0.5f, bodyTop});
        body.setFillColor(style.color);
        target.draw(body);
    }
};

class IntercepterIconDrawer final : public IconDrawer {
public:
    void draw(sf::RenderTarget& target, const IconStyle& style) const override {
        const float cx = style.center.x;
        const float cy = style.center.y;
        const float hight = style.size;
        sf::ConvexShape shape;
        sf::ConvexShape nozzle;
        if(style.type == 0) {
            shape.setFillColor(style.color);
            nozzle.setFillColor(style.color);
        } else {
            sf::Color color = style.color;
            color.a = 64;
            shape.setFillColor(color);
            nozzle.setFillColor(color);
        }
        shape.setOutlineThickness(0.f);
        shape.setPointCount(6);
        nozzle.setOutlineThickness(0.f);
        nozzle.setPointCount(4);
        //上切角矩形
        shape.setPoint(0, {cx - hight * 0.18f, cy + hight * 0.4f});
        shape.setPoint(1, {cx + hight * 0.18f, cy + hight * 0.4f});
        shape.setPoint(2, {cx + hight * 0.18f, cy - hight * 0.47f});
        shape.setPoint(3, {cx + hight * 0.15f, cy - hight * 0.5f});
        shape.setPoint(4, {cx - hight * 0.15f, cy - hight * 0.5f});
        shape.setPoint(5, {cx - hight * 0.18f, cy - hight * 0.47f});
        target.draw(shape);
        //喷口
        nozzle.setPoint(0, {cx - hight * 0.1f, cy + hight * 0.4f});
        nozzle.setPoint(1, {cx + hight * 0.1f, cy + hight * 0.4f});
        nozzle.setPoint(2, {cx + hight * 0.12f, cy + hight * 0.5f});
        nozzle.setPoint(3, {cx - hight * 0.12f, cy + hight * 0.5f});
        target.draw(nozzle);
    }
};

class ASMdrawerIcon final : public IconDrawer {
    public:
    void draw(sf::RenderTarget& target, const IconStyle& style) const override {
        const float cx = style.center.x;
        const float cy = style.center.y;
        const float hight = style.size;
        sf::ConvexShape shape;
        sf::ConvexShape nozzle;
        if(style.type == 0) {
            shape.setFillColor(style.color);
            nozzle.setFillColor(style.color);
        } else {
            sf::Color color = style.color;
            color.a = 64;
            shape.setFillColor(color);
            nozzle.setFillColor(color);
        }
        shape.setOutlineThickness(0.f);
        shape.setPointCount(6);
        nozzle.setOutlineThickness(0.f);
        nozzle.setPointCount(4);
        //上切角矩形
        shape.setPoint(0, {cx - hight * 0.18f, cy - hight * 0.6f});
        shape.setPoint(1, {cx - hight * 0.08f, cy - hight * 1.f});
        shape.setPoint(2, {cx + hight * 0.08f, cy - hight * 1.f});
        shape.setPoint(3, {cx + hight * 0.18f, cy - hight * 0.6f});
        shape.setPoint(4, {cx + hight * 0.18f, cy + hight * 0.8f});
        shape.setPoint(5, {cx - hight * 0.18f, cy + hight * 0.8f});
        target.draw(shape);
        //喷口
        nozzle.setPoint(0, {cx - hight * 0.1f, cy + hight * 0.8f});
        nozzle.setPoint(1, {cx + hight * 0.1f, cy + hight * 0.8f});
        nozzle.setPoint(2, {cx + hight * 0.12f, cy + hight * 0.9f});
        nozzle.setPoint(3, {cx - hight * 0.12f, cy + hight * 0.9f});
        target.draw(nozzle);
    }
};

class BoosterIcon final : public IconDrawer {
    void draw(sf::RenderTarget& target, const IconStyle& style) const override {
        const float cx = style.center.x;
        const float cy = style.center.y;
        const float hight = style.size;
        sf::ConvexShape shape;
        sf::ConvexShape nozzle;
        if(style.type == 0) {
            shape.setFillColor(style.color);
            nozzle.setFillColor(style.color);
        } else {
            sf::Color color = style.color;
            color.a = 64;
            shape.setFillColor(color);
            nozzle.setFillColor(color);
        }
        shape.setOutlineThickness(0.f);
        shape.setPointCount(8);
        nozzle.setOutlineThickness(0.f);
        nozzle.setPointCount(4);
        //全切角矩形
        shape.setPoint(0, {cx - hight * 0.18f, cy - hight * 0.71f});
        shape.setPoint(1, {cx - hight * 0.12f, cy - hight * 0.8f});
        shape.setPoint(2, {cx + hight * 0.12f, cy - hight * 0.8f});
        shape.setPoint(3, {cx + hight * 0.18f, cy - hight * 0.71f});
        shape.setPoint(4, {cx + hight * 0.18f, cy + hight * 0.61f});
        shape.setPoint(5, {cx + hight * 0.08f, cy + hight * 0.7f});
        shape.setPoint(6, {cx - hight * 0.08f, cy + hight * 0.7f});
        shape.setPoint(7, {cx - hight * 0.18f, cy + hight * 0.61f});
        target.draw(shape);
        nozzle.setPoint(0, {cx - hight * 0.08f, cy + hight * 0.7f});
        nozzle.setPoint(1, {cx + hight * 0.08f, cy + hight * 0.7f});
        nozzle.setPoint(2, {cx + hight * 0.15f, cy + hight * 0.9f});
        nozzle.setPoint(3, {cx - hight * 0.15f, cy + hight * 0.9f});
        target.draw(nozzle);
    }
};

class BoostedIntercepterIcon final : public IconDrawer {
    void draw(sf::RenderTarget& target, const IconStyle& style) const override {
        const float cx = style.center.x;
        const float cy = style.center.y;
        const float hight = style.size;
        UiIcon::draw(target, "intercepter", {cx, cy - hight * 0.45f}, style.color, hight * 0.8f, style.type);
        UiIcon::draw(target, "booster", {cx, cy + hight * 0.62f}, style.color, hight * 0.8f, style.type);
    }
};

class BulletIcon final : public IconDrawer{
    void draw(sf::RenderTarget& target, const IconStyle& style) const override {
        const float cx = style.center.x;
        const float cy = style.center.y;
    }
};

const SquareDrawer kFallback;
const LockDrawer   kLock;
const IntercepterIconDrawer kIntercepter;
const ASMdrawerIcon kASM;
const BoosterIcon kBooster;
const BoostedIntercepterIcon kBoostedIntercepter;

// 名字 → 绘制器。
// ★ 数组长度 = 条目数，新增符号时同步改长度并在下面补条目。
struct Entry {
    std::string_view  name;
    const IconDrawer* drawer;
};
constexpr std::array<Entry, 5> kTable{{
    {"lock", &kLock},
    {"intercepter", &kIntercepter},
    {"asm", &kASM},
    {"booster", &kBooster},
    {"boosted_intercepter", &kBoostedIntercepter},
}};

const IconDrawer& resolve(std::string_view name) {
    if (!name.empty()) {
        for (const Entry& e : kTable)
            if (e.name == name) return *e.drawer;
    }
    return kFallback;
}

}  // namespace

void draw(sf::RenderTarget& target, std::string_view name,
          sf::Vector2f center, sf::Color color, float sizePx, int type) {
    if (sizePx <= 0.f || color.a == 0) return;
    resolve(name).draw(target, IconStyle{center, sizePx, color, type});
}

}  // namespace UiIcon
