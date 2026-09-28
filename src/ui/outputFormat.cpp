#include "outputFormat.h"
#include <cstdio>
#include <cmath>
#include <cstring>

namespace outputFormat {

std::string numFormat(double value, const char* unit, Style style, int digits) {
    const bool isMass     = unit && std::strcmp(unit, "kg") == 0;    // kg → 质量专用阶梯
    const bool isMassFlow = unit && std::strcmp(unit, "kg/s") == 0;  // kg/s → 质量流率专用阶梯
    const bool isTime     = unit && std::strcmp(unit, "s") == 0;     // s → 时间专用阶梯（★非 1000 进制）
    const bool specialUnit = isMass || isMassFlow || isTime;   // 单位已内嵌进阶梯标签，不额外拼单位

    if (std::isnan(value)) return "nan";
    if (std::isinf(value)) {
        // 质量(kg)沿用历史：inf 不拼单位；质量流率(kg/s)/时间(s)保留单位，避免失去语义
        std::string s = (value > 0) ? "inf" : "-inf";
        if (isMassFlow) s += " kg/s";
        else if (isTime) s += " s";
        else if (unit && unit[0] && !isMass) s += unit;
        return s;
    }
    const double av = std::fabs(value);

    // ── 范围兜底 ──
    // 精确零
    if (value == 0.0) {
        std::string s = specialUnit ? "0" : "0";
        if (!specialUnit && unit && unit[0]) s += unit;
        if (isMass)          s += " kg";
        else if (isMassFlow) s += " kg/s";
        else if (isTime)     s += " s";
        return s;
    }
    // ≥ 1e18 计为 inf（质量 kg 沿用历史不拼单位；质量流率 kg/s / 时间 s 保留单位）
    if (av >= 1e18) {
        std::string s = "inf";
        if (isMassFlow) s += " kg/s";
        else if (isTime) s += " s";
        else if (unit && unit[0] && !isMass) s += unit;
        return s;
    }
    // |值| < 1e-6 显示 0（abs 判断；专用单位保留最小档 ug/ug/s，不套用 0 兜底）
    if (!specialUnit && av < 1e-6) {
        std::string s = "0";
        if (unit && unit[0]) s += unit;
        return s;
    }
    // ── 专用单位：低于最小档(ug=1e-9 / ug/s=1e-9 / us=1e-6) → 归零，防浮点残差(e-14)以科学计数外泄 ──
    if (specialUnit && av < (isTime ? 1e-6 : 1e-9)) {
        if (isTime) return "0 s";
        return isMass ? "0 kg" : "0 kg/s";
    }

    char buf[64];

    // 定点小数：正常显示 x 位小数（注意：这里是小数位，不是有效数字）
    if (style == Style::Fixed) {
        int dec = (digits < 0) ? 2 : digits;
        snprintf(buf, sizeof(buf), "%.*f", dec, value);
        std::string out(buf);
        if (unit && unit[0]) out += unit;
        return out;
    }

    // 科学计数（e 记法 / ×10 记法）：mantissa ∈ [1,10)
    if (style == Style::SciE || style == Style::Times10) {
        int sig = (digits < 0) ? 2 : digits;
        int exp = 0;
        if (av != 0.0) exp = (int)std::floor(std::log10(av));
        const double m = value / std::pow(10.0, exp);
        snprintf(buf, sizeof(buf), "%.*g", sig, m);
        std::string out(buf);
        if (style == Style::SciE) { out += "e";   out += std::to_string(exp); }
        else                     { out += "*10^"; out += std::to_string(exp); }
        if (unit && unit[0]) out += unit;
        return out;
    }

    // 前缀记法：mantissa ∈ [1,1000)
    int sig = (digits < 0) ? 4 : digits;

    // ── 专用阶梯：质量 (kg) 与质量流率 (kg/s)，标签自带单位后缀，不再附加单位串 ──
    if (specialUnit) {
        auto ladder = [&](double scale, const char* label) {
            const double m = value / scale;
            snprintf(buf, sizeof(buf), "%.*g", sig, m);
            return std::string(buf) + label;
        };
        if (isTime) {
            // 时间专用阶梯 ★进制不规则：s→min 60、min→h 60、h→d 24、d→y 365
            // （y = 365 d；未计闰年/儒略年 —— 要换口径直接改此表）
            struct { double s; const char* l; } tbl[] = {
                {1e-6,       "us"},   // 微秒
                {1e-3,       "ms"},   // 毫秒
                {1.0,        "s"},    // 秒
                {60.0,       "min"},  // 分
                {3600.0,     "h"},    // 时（60 min）
                {86400.0,    "d"},    // 天（24 h）
                {31536000.0, "y"},    // 年（365 d）
            };
            for (int i = (int)(sizeof(tbl)/sizeof(tbl[0])) - 1; i >= 0; --i)
                if (av >= tbl[i].s) return ladder(tbl[i].s, tbl[i].l);
            return ladder(1.0, "s");   // 兜底（实际到不了：上面已按 us 下限归零）
        }
        if (isMass) {
            struct { double s; const char* l; } tbl[] = {
                {1e-9,"ug"}, {1e-3,"g"}, {1e0,"kg"}, {1e3,"t"}, {1e6,"Kt"}, {1e9,"Mt"}, {1e15,"Tt"},
            };
            for (int i = (int)(sizeof(tbl)/sizeof(tbl[0])) - 1; i >= 0; --i)
                if (av >= tbl[i].s) return ladder(tbl[i].s, tbl[i].l);
            return ladder(1.0, "kg");
        } else {  // isMassFlow
            struct { double s; const char* l; } tbl[] = {
                {1e-9,"ug/s"}, {1e-6,"mg/s"}, {1e-3,"g/s"}, {1e0,"kg/s"},
                {1e3,"t/s"}, {1e6,"Kt/s"}, {1e9,"Mt/s"}, {1e12,"Gt/s"},
            };
            for (int i = (int)(sizeof(tbl)/sizeof(tbl[0])) - 1; i >= 0; --i)
                if (av >= tbl[i].s) return ladder(tbl[i].s, tbl[i].l);
            return ladder(1.0, "kg/s");
        }
    }

    // 通用阶梯：u/m/K/M/G/T/P，前缀后接单位
    struct { double s; const char* l; } tbl[] = {
        {1e-6,"u"},{1e-3,"m"},{1e0,""},{1e3,"K"},{1e6,"M"},{1e9,"G"},{1e12,"T"},{1e15,"P"},
    };
    double scale = 1.0; const char* label = "";
    for (int i = (int)(sizeof(tbl)/sizeof(tbl[0])) - 1; i >= 0; --i)
        if (av >= tbl[i].s) { scale = tbl[i].s; label = tbl[i].l; break; }
    const double m = value / scale;
    snprintf(buf, sizeof(buf), "%.*g", sig, m);
    std::string out(buf);
    out += label;
    if (unit && unit[0]) out += unit;
    return out;
}

} // namespace outputFormat
