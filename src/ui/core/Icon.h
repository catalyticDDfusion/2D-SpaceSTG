#pragma once
#include <SFML/Graphics.hpp>
#include <string_view>

// ============================================================
// UiIcon — 按名字绘制单色图标
// ============================================================
// 名字全小写 + 下划线，严格匹配；未登记的名字画兜底空心方块。
namespace UiIcon {

// 一次绘制的参数
struct IconStyle {
    sf::Vector2f center;
    float        size;     // 边长（屏幕像素）
    sf::Color    color;
    int          type;     // 变体档位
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
