#pragma once
#include <SFML/Graphics.hpp>
#include "core/Control.h"
#include "../contract/TelemetrySnapshot.h"
#include "Widget.h"   // TextRender（档位名）

// ============================================================
// ReactorTelegraphControl — 反应堆车钟（Engine Order Telegraph）
// ============================================================
// 以窗口右上角为圆心，4 段扇弧向左下展开，每段写一个档位名。
// 最外缘一枚朝内的细等腰三角游标，随当前反应堆档位平滑转动。
// 点击扇弧 → 向 CommandQueue 发对应档位命令。
//
// 与 UIControl 基类的关系：
//   - 输入：handleEvent 命中扇弧 → push UICommand（Control 职责）
//   - 显示：bind(snap) 读 reactorMode 定目标档 + render 绘制（Instrument 职责）
//   因两种职责都要，额外提供 bind/update，由 GameUI 直接调用（GameUI 持具体类型）。
// ============================================================
class ReactorTelegraphControl : public UIControl {
public:
    ReactorTelegraphControl();

    /// 读遥测：当前反应堆档位 → 游标目标槽位
    void bind(const TelemetrySnapshot& snap);
    /// 每帧推进游标弹簧动画
    void update(float dt);

    void handleEvent(const sf::Event& event, const sf::RenderWindow& window,
                     CommandQueue& cmdQueue) override;
    void render(sf::RenderWindow& window) override;
    void layoutForWindow(const sf::RenderWindow& window) override;

private:
    // 命中检测：像素点落在哪个扇弧（-1 = 未命中）
    int  slotAtPixel(const sf::Vector2f& pixel) const;
    // 绘制单个扇弧（active = 当前档位高亮）
    void drawArc(sf::RenderWindow& window, int slot, bool active) const;

    sf::Vector2f m_pivot{0.f, 0.f};   // 圆心（右上角）
    int   m_targetSlot = 0;           // 目标档位（由 bind 更新）
    float m_cursorDeg  = 90.f;        // 游标当前角度（度）
    float m_cursorVel  = 0.f;         // 游标角速度（度/秒）

    TextRender m_text;                // 复用：逐段设文字/旋转/颜色
};
