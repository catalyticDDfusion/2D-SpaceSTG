#pragma once
#include <SFML/Graphics.hpp>
#include "core/Instrument.h"
#include "Widget.h"                       // TextRender
#include "../contract/TelemetrySnapshot.h"
#include <cstddef>
#include <functional>
#include <string>
#include <vector>

// ============================================================
// TimeSeries — 时序图基类（环形缓冲 + 采样 + 图框 + 图例 + 刻度标签）
// ============================================================
// ★ 曲线以【取值函数】注入：本类不认识任何遥测字段名。
// ★ 量程属于【图】不属于【系列】—— 同图共用一套 m_lo/m_hi。
// ============================================================
class TimeSeries : public Instrument {
public:
    using Getter = std::function<float(const TelemetrySnapshot&)>;

    TimeSeries(float x, float y);
    ~TimeSeries() override = default;

    /// 追加一条曲线（须在首次 bind 之前调用完）。name/unit 用字符串字面量，本类不拥有。
    /// ★ unit 必须传【基单位符号】且值也换算到基单位 —— 图例/刻度都走 numFormat，
    ///   它自带 SI 前缀，传 "MPa" 会叠成 "1.6MMPa"。"" = 无量纲。
    void addSeries(Getter get, sf::Color color, const char* name, const char* unit);

    void setPosition(float x, float y);

    void bind(const TelemetrySnapshot& snap) override;   // 每帧取值 + 按节拍采样
    void render(sf::RenderWindow& window) override;      // 图框 + 曲线 + 右侧刻度 + 图例

    /// 内容高度 = 图框高 + 图例整块（图例行数 = 曲线条数，故不能是 static）
    float contentHeight() const;

protected:
    struct Series {
        Getter             get;
        sf::Color          color;
        const char*        name = "";   // 图例用（驻留字符串，本类不拥有）
        const char*        unit = "";   // 图例/刻度单位；"" = 无量纲
        float              last = 0.f;  // 当前值（每帧更新）
        std::vector<float> samples;     // 定长环形缓冲（存【原始值】，不存归一化值）
        std::size_t        head  = 0;   // 下一个写入位置
        std::size_t        count = 0;   // 已写入点数（≤ samples.size()）
    };

    static std::size_t firstIndex(const Series& s) {
        return (s.count < s.samples.size()) ? 0u : s.head;
    }

    virtual void updateRange() = 0;                  // 重算本帧量程 m_lo/m_hi（有新采样点时调）
    virtual void drawPlot(sf::RenderWindow& window, const sf::FloatRect& inner) = 0;
    virtual std::string scaleLabelHi() const = 0;    // 右侧刻度上/下两行（走 numFormat）
    virtual std::string scaleLabelLo() const = 0;

    // 取值之后、写缓冲与画图例之前改写 s.last —— 默认什么都不做。
    // ★ 份额图在这里把【原始值】归一化成百分比：缓冲和图例存的都是百分比。
    virtual void normalizeValues() {}

    float yToPixel(float v, const sf::FloatRect& inner) const;   // 值 → 绘图区像素 y

    float legendHeight() const;
    void  drawLegend(sf::RenderWindow& window);          // 值走 outputFormat::numFormat
    void  drawScaleLabels(sf::RenderWindow& window, const sf::FloatRect& inner);

    float m_x = 0.f, m_y = 0.f;
    int   m_tick = 0;                  // 采样节拍（每 SAMPLE_EVERY 帧一采）
    float m_lo = 0.f, m_hi = 1.f;      // ★ 本帧量程（图级，非系列级）
    // 图例排版：false = 逐条【竖排】（默认）；true = 全部挤在【一行横排】（比例图用）
    bool  m_legendHorizontal = false;
    std::vector<Series> m_series;
    sf::RectangleShape  m_frame;
    TextRender          m_labelHi, m_labelLo;   // 框右外侧：上/下限两个数字

    // 图例：名字是常量 → 每条曲线各存一个对象（命中内容缓存）；数值每帧在变 → 共用一个。
    // ★ 旧写法是一个【每帧新建】的对象轮流画名字和数值，两者互相覆盖 ⇒ 名字也被每帧重排。
    std::vector<TextRender> m_legendNames;   // 与 m_series 同序
    TextRender              m_legendValue;
};
