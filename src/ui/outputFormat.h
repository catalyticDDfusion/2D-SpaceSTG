#pragma once
// ============================================================
// outputFormat — 通用科学计数格式化模块
//   输入：单位字符串 + 数值(double，float/int 自动转) + 格式(显示格式 + 保留有效数字)
//   输出：std::string，如 numFormat(114514000, "T", Style::Prefix, 6) → "114.514MT"
// ============================================================
#include <string>

namespace outputFormat {

enum class Style {
    SciE,       // X.XeX       科学计数 e 记法   (1.145e8)
    Prefix,     // xxx.xM      工程前缀记法      (114.5M)
    Times10,    // X.X*10^X    乘法记法          (1.145*10^8)
    Fixed,      // xxxxxxxxxx.xx 定点小数        (12345678.90)
};

// 通用科学计数格式化
//   value : 数值（double；float/int 自动提升）
//   unit  : 单位字符串（可空），拼在结果末尾（无空格，如 "MT"）
//   style : 显示格式
//   digits: SciE/Prefix/Times10 = 有效数字位数；Fixed = 小数位数（特殊，非有效数字）。
//           digits<0 时按模板默认：SciE/Times10=2、Prefix=4、Fixed=2。
std::string numFormat(double value, const char* unit, Style style, int digits = -1);

} // namespace outputFormat
