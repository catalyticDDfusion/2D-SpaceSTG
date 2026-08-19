#pragma once
#include <SFML/Graphics/Color.hpp>
#include <charconv>
#include <cstdio>
#include <string>

// ============================================================
// ValueParse — 共享值解析/格式化工具
// ============================================================
// ShipConfigIO（txt 读取）的 float/int/bool/string/color 解析统一走这里，
// 杜绝"语义相同、精度不同"的分叉（A1 的 %.6g 截断即由此生）。
// 所有 parse 函数内部先 trim，返回 false 表示非法输入。
// ============================================================

namespace ValueParse {

inline std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

inline bool parseFloat(const std::string& s, float& out) {
    std::string t = trim(s);
    if (t.empty()) return false;
    float f = 0.f;
    auto res = std::from_chars(t.data(), t.data() + t.size(), f);
    if (res.ec != std::errc() || res.ptr != t.data() + t.size()) return false;
    out = f;
    return true;
}

inline bool parseInt(const std::string& s, int& out) {
    std::string t = trim(s);
    if (t.empty()) return false;
    int i = 0;
    auto res = std::from_chars(t.data(), t.data() + t.size(), i);
    if (res.ec != std::errc() || res.ptr != t.data() + t.size()) return false;
    out = i;
    return true;
}

inline bool parseBool(const std::string& s, bool& out) {
    std::string t = trim(s);
    if (t == "true"  || t == "1") { out = true;  return true; }
    if (t == "false" || t == "0") { out = false; return true; }
    return false;
}

// 裸 token 或 "带引号字符串"（支持 \" \\ 转义）→ 解码为普通字符串
inline bool parseString(const std::string& in, std::string& out) {
    std::string s = trim(in);
    if (s.size() >= 2 && s.front() == '"') {
        std::string r;
        for (size_t i = 1; i < s.size(); ++i) {
            if (s[i] == '\\' && i + 1 < s.size()) { r += s[i + 1]; ++i; }
            else if (s[i] == '"') {
                if (i != s.size() - 1) return false;   // 引号必须在末尾
                break;
            }
            else r += s[i];
        }
        out = r;
        return true;
    }
    out = s;
    return true;
}

inline bool parseColor(const std::string& s, sf::Color& out) {
    int r = 0, g = 0, b = 0;
    if (std::sscanf(s.c_str(), "%d,%d,%d", &r, &g, &b) != 3) return false;
    out = sf::Color(static_cast<std::uint8_t>(r), static_cast<std::uint8_t>(g),
                    static_cast<std::uint8_t>(b));
    return true;
}

// 编辑器文本框显示：三位小数四舍五入（%.3f），再去掉尾随 0 与尾随小数点
//   （1000.000→1000, 12.114451→12.114, 1.10000000000005→1.1）。
// 显示侧与保存侧共用同一格式 —— 编辑器初次显示、提交后重显示、以及
// ShipConfigIO::save 写盘全部走这里，聚焦/失焦与往返都不漂移。
inline std::string formatFloat(float v) {
    char buf[48];
    std::snprintf(buf, sizeof buf, "%.3f", static_cast<double>(v));
    std::string s(buf);
    if (!s.empty() && s.find('.') != std::string::npos) {
        size_t n = s.find_last_not_of('0');
        if (s[n] == '.') --n;              // "1.000" → "1"
        s.erase(n + 1);
    }
    return s;
}

// 定点小数：p 位小数（编辑器显示用，如厚度显示到 3 位）
inline std::string formatFixed(float v, int p) {
    char buf[48];
    std::snprintf(buf, sizeof buf, "%.*f", p, static_cast<double>(v));
    return std::string(buf);
}

}  // namespace ValueParse
