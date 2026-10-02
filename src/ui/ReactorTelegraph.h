#pragma once
#include <SFML/Graphics.hpp>
#include "core/Control.h"
#include "../contract/TelemetrySnapshot.h"
#include "Widget.h"   // TextRender（档位名）

// ============================================================
// ReactorTelegraphControl — 反应堆车钟（Engine Order Telegraph）
// ============================================================
// 以窗口右上角为圆心，4 段扇弧向左下展开，每段写一个档位名。
// 内外两枚朝内的细等腰三角游标（均弹簧缓动）：外 = UI 记下的目标档位、
//   内 = 遥测实际档位。
// 点击扇弧 → 向 CommandQueue 发对应档位命令。
//
// 与 UIControl 基类的关系：
//   - 输入：handleEvent 命中扇弧 → push UICommand（Control 职责）
//   - 显示：bind(snap) 读 reactorMode 得实际档 + render 绘制（Instrument 职责）
//   因两种职责都要，额外提供 bind，由 GameUI 直接调用（GameUI 持具体类型）。
// ============================================================
class ReactorTelegraphControl : public UIControl {
public:
    ReactorTelegraphControl();

    /// 读遥测：反应堆实际档位
    void bind(const TelemetrySnapshot& snap);
    /// 每帧推进游标弹簧动画
    void update(float dt);

    // 返回 true = 命中扇弧（事件被消费）
    bool handleEvent(const sf::Event& event, const sf::RenderWindow& window,
                     CommandQueue& cmdQueue) override;
    void render(sf::RenderWindow& window) override;
    void layoutForWindow(const sf::RenderWindow& window) override;

private:
    // 命中检测：像素点落在哪个扇弧（-1 = 未命中）
    int  slotAtPixel(const sf::Vector2f& pixel) const;
    // 绘制单个扇弧（active = 当前档位高亮）
    void drawArc(sf::RenderWindow& window, int slot, bool active) const;

    sf::Vector2f m_pivot{0.f, 0.f};   // 圆心（右上角）
    int  m_targetSlot = 0;            // 目标档位（UI 自己存：点击扇弧时更新）
    int  m_actualSlot = 0;            // 实际档位（bind 从遥测读）
    bool m_targetSet  = false;        // 玩家还没下过令 → 目标跟随实际
    float m_cursorDeg = 0.f;          // 内箭当前角度（弹簧缓动）
    float m_cursorVel = 0.f;          // 内箭角速度（度/秒）
    float m_targetDeg = 0.f;          // 外箭当前角度（弹簧缓动）
    float m_targetVel = 0.f;          // 外箭角速度（度/秒）

    TextRender m_text;                // 复用：逐段设文字/旋转/颜色
};
