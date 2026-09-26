#pragma once
#include <SFML/Graphics.hpp>
#include "core/Instrument.h"
#include "../contract/TelemetrySnapshot.h"
#include <cstddef>
#include <functional>
#include <vector>

// ============================================================
// Chart — 时间序列折线图（Instrument）
// ============================================================
// 本仓库原本【没有任何】折线图或历史缓存（slider 与 LogBar 都只存"当前值"），故从零实现：
//   每条曲线 = 一个定长环形缓冲；bind() 每 ChartLayout::SAMPLE_EVERY 帧采一个点；
//   render() 用 sf::VertexArray(LineStrip) 把点连成折线。
// 纵轴【自动量程】：按窗口内实测 min/max 归一化，并施加 ChartLayout::MIN_RANGE 下限 ——
//   否则序列接近常数时，极小的抖动会被放大成满屏噪声。
//
// ★ 曲线以"取值函数"注入（Getter），本类不必知道任何遥测字段名：
//   增删曲线只改 GameUI 的构造处，图表本身不随遥测字段变化（守住 contract 边界）。
// ============================================================
class Chart : public Instrument {
public:
    using Getter = std::function<float(const TelemetrySnapshot&)>;

    Chart(float x, float y);   // 左上角（内容基区坐标）

    /// 追加一条曲线（须在首次 bind 之前调用完毕）。
    /// name/unit 供图例显示；用【字符串字面量】即可 —— 本类不拥有其生命周期。
    /// unit 传 "" 表示该量无量纲（图例就不带单位）。
    void addSeries(Getter get, sf::Color color, const char* name, const char* unit);

    /// 重新定位（左侧栏纵向堆叠时由 GameUI 每帧调用）
    void setPosition(float x, float y);

    void bind(const TelemetrySnapshot& snap) override;
    void render(sf::RenderWindow& window) override;

    /// 内容高度（供 GameUI 计算所属信息框的基区大小）
    /// ★ 必须是【成员】而非 static：图例行数 = 曲线条数，静态算不出来。
    float contentHeight() const;

private:
    struct Series {
        Getter             get;
        sf::Color          color;
        const char*        name = "";  // 图例用（驻留字符串，本类不拥有）
        const char*        unit = "";  // 图例单位；"" = 无量纲
        float              last = 0.f; // 当前值（每帧更新，图例显示用）
        std::vector<float> samples;   // 定长环形缓冲
        std::size_t        head  = 0; // 下一个写入位置
        std::size_t        count = 0; // 已写入点数（≤ samples.size()）
        float              lo = 0.f;  // 本帧量程下界（已含 MIN_RANGE 下限）
        float              hi = 1.f;  // 本帧量程上界
    };

    /// 图例整块高度（0 = 无曲线）；contentHeight() = 图高 + 它
    float legendHeight() const;

    /// 画图例：逐行 色块 + 名称 + 当前值（值用 %.3g，量纲差异大故不固定小数位）
    /// ★ 非 const：TextRender 的 setText 非 const（局部对象，故不必开 mutable 成员）
    void drawLegend(sf::RenderWindow& window);

    // 环形缓冲里"最老一点"的下标：未写满时数据在 [0,count)，写满后最老点在 head
    static std::size_t firstIndex(const Series& s) {
        return (s.count < s.samples.size()) ? 0u : s.head;
    }

    float m_x = 0.f, m_y = 0.f;
    int   m_tick = 0;             // 采样节拍计数
    std::vector<Series> m_series;
    sf::VertexArray     m_line;   // 复用：折线（每帧 clear + append）
    sf::RectangleShape  m_frame;  // 外框
};
