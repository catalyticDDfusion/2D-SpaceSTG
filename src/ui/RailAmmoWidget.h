#pragma once
#include <SFML/Graphics.hpp>
#include <string>
#include <vector>
#include "../contract/TelemetrySnapshot.h"
#include "Widget.h"   // TextRender

// ============================================================
// RailAmmoWidget — 倾斜发射器弹药 HUD（纯视觉）
// ============================================================
// 屏幕像素坐标；只用 sf::RectangleShape。
// 支持 1 块或一对对称模块并排：
//   上=各自 current/capacity；下=各自 reload/max；
//   模块名只在整组最右边画一份。
// 网格 = tubesAcross × rows，方块 1:1，格间与轮廓同宽；
// 重装次数为底部横向分段条，消耗一段变灰一段。
// ============================================================
class RailAmmoWidget {
public:
    RailAmmoWidget();

    // a = 源/首块；b = 镜像块（可空）；moduleName 只画一次。
    void setData(const TelemetrySnapshot::RailAmmoStatus& a,
                 const TelemetrySnapshot::RailAmmoStatus* b,
                 const char* moduleName);
    void clear();
    void setPosition(const sf::Vector2f& topLeft) { m_pos = topLeft; }

    bool  visible() const { return m_visible; }
    float width()   const { return m_totalW; }
    float height()  const { return m_totalH; }
    float bottom()  const { return m_pos.y + m_totalH; }

    void render(sf::RenderWindow& window);

private:
    void rebuildLayout();

    TelemetrySnapshot::RailAmmoStatus m_items[2]{};
    int          m_count = 0;
    std::string  m_moduleName;

    bool         m_visible = false;
    sf::Vector2f m_pos{0.f, 0.f};
    int          m_cols   = 1;
    int          m_rows   = 1;
    unsigned     m_cellPx = 1;   // 方格边长（整数像素）
    float        m_baseW  = 0.f;
    float        m_baseH  = 0.f;
    float        m_gridW  = 0.f;
    float        m_gridH  = 0.f;
    float        m_stripBlock = 0.f; // 分段条占高（间距 + 条高）
    float        m_totalW = 0.f;   // 1~2 块并排总宽
    float        m_totalH = 0.f;   // 上文字 + 基底 + 分段条 + 下文字
    std::vector<int> m_rank;       // 格索引 → 抽取顺序（0 最早）

    TextRender m_topText[2];       // 各自 current/capacity
    TextRender m_bottomText[2];    // 各自 reload/max
    TextRender m_nameText;         // 整组最右一份
};
