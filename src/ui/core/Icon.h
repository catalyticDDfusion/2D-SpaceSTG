#pragma once
#include <SFML/Graphics.hpp>
#include <string_view>

// ============================================================
// UiIcon — 按名字绘制单色矢量图标
// ============================================================
// 唯一入口：UiIcon::draw(target, name, center, color, sizePx, type)。
// 名字全小写 + 下划线，严格匹配；未登记的名字一律落到兜底符号（空心正方形）。
// 具体符号由 IconDrawer 派生类实现，注册表在 Icon.cpp；新增符号不改调用点。
// type 是「同一符号的开关/变体」参数，含义由各绘制器自己定义（见 lock：0 上锁 / 1 解锁）。
namespace UiIcon {

// 一次绘制的只读参数（尺寸为屏幕像素）
struct IconStyle {
    sf::Vector2f center;   // 图标中心
    float        size;     // 外接方框边长
    sf::Color    color;    // 含 alpha，档位由调用方给
    int          type;     // 符号内部的变体 / 开关档位（默认 0）
};

// 单个符号的绘制器：无状态、const；各自决定用哪些 SFML 图元
class IconDrawer {
public:
    virtual ~IconDrawer() = default;
    virtual void draw(sf::RenderTarget& target, const IconStyle& style) const = 0;
};

// 入口：查表失败（含空名）→ 兜底空心方块；sizePx <= 0 或 color 全透明 → 不绘制
void draw(sf::RenderTarget& target, std::string_view name,
          sf::Vector2f center, sf::Color color,
          float sizePx = 16.f, int type = 0);
} // namespace UiIcon
