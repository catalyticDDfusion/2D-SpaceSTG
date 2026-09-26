#pragma once
#include <SFML/Graphics.hpp>
#include "core/Control.h"
#include "../contract/TelemetrySnapshot.h"
#include "Widget.h"   // TextRender（当前档位中文读数）

// ============================================================
// ReactorTelegraphControl — 反应堆车钟（Engine Order Telegraph）
// ============================================================
// 以窗口右上角为圆心，5 段扇弧向左下展开，每段一枚朝圆心的箭头（不写文字）。
// 当前档位 = 对应扇弧高亮 + 弧带内侧固定位置显示中文档位名
//            （停堆 / 启动 / 怠速 / 加力 / 泄压）。
// 点击扇弧 → 向 CommandQueue 发对应档位命令。
//
// ★ 每个档位有两个名字，职责不同，切勿混用：
//     key     —— 英文，用于与遥测 reactorMode 做 strcmp 匹配。
//                sim 层不负责本地化，遥测里始终是英文，故匹配键必须是英文。
//     labelZh —— 中文，只用于显示。
//   （改造前二者是同一个字段，翻译显示文字会直接打断档位匹配。）
//
// 与 UIControl 基类的关系：
//   - 输入：handleEvent 命中扇弧 → push UICommand（Control 职责）
//   - 显示：bind(snap) 读 reactorMode 定当前档 + render 绘制（Instrument 职责）
//   因两种职责都要，额外提供 bind，由 GameUI 直接调用（GameUI 持具体类型）。
// ============================================================
class ReactorTelegraphControl : public UIControl {
public:
    ReactorTelegraphControl();

    /// 读遥测：当前反应堆档位 → m_slot
    void bind(const TelemetrySnapshot& snap);

    void handleEvent(const sf::Event& event, const sf::RenderWindow& window,
                     CommandQueue& cmdQueue) override;
    void render(sf::RenderWindow& window) override;
    void layoutForWindow(const sf::RenderWindow& window) override;

    /// 该像素是否落在【可点击的扇弧】上 —— 供"点车钟时不开火"判定用。
    /// ★ 刻意只认扇弧本身（= slotAtPixel 的命中区），不是整块包围盒：
    ///   车钟是贴在窗口右上角的扇环，按包围盒算会吞掉右上一大片扳机
    ///   （比"点车钟顺手开一炮"更糟，类内原注释就警告过这一点）。
    bool capturesPixel(const sf::Vector2i& pixel) const;

private:
    // 命中检测：像素点落在哪个扇弧（-1 = 未命中）
    int slotAtPixel(const sf::Vector2f& pixel) const;
    // 绘制单个扇弧（active = 当前档位高亮）
    void drawArc(sf::RenderWindow& window, int slot, bool active) const;
    // 绘制单个档位箭头（尖朝圆心；active = 当前档位）
    void drawArrow(sf::RenderWindow& window, int slot, bool active) const;

    sf::Vector2f m_pivot{0.f, 0.f};   // 圆心（右上角）
    int m_slot = 0;                   // 当前档位（由 bind 更新）

    TextRender m_text;                // 复用：画当前档位中文读数
};
