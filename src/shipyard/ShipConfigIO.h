#pragma once
#include "ShipConfig.h"
#include <deque>
#include <iosfwd>
#include <string>

// ============================================================
// ShipConfigIO — 舰船配置的文本读取/写出 (data/ships/*.txt)
// ============================================================
// ShipConfig 是纯数据 → 序列化只是加一层文本边界，物理算法零改动。
// 格式：分节文本（见 ShipConfigIO.cpp 顶部注释）。
// 枚举 / 材料按名字存储，加载时查表映射回值 / 指针。
// 设计决策：
//   - txt 是舰船配置唯一数据源（PrefabShips 已清空）。
//   - 字符串字段（const char*）由 ShipDocument.strings 承载生命周期，
//     cfg 使用期间 doc 必须保持存活。
//   - save 与 load 共享同一格式（float 用 %.9g 无损往返），
//     save 写出的文件保证能被 load 严格校验通过。
// ============================================================

namespace ShipConfigIO {

    // ── 从文件加载的舰船文档 ──
    // cfg 内所有 const char* 字段指向 strings 中的存储；
    // strings 用 deque 保证元素地址稳定（push 不失效 c_str()）。
    struct ShipDocument {
        ShipConfig cfg;
        std::deque<std::string> strings;
    };

    // 从 path 加载 → out（先填默认值再覆盖；未知字段/枚举报错带行号）。
    bool load(ShipDocument& out, const std::string& path, std::string* err = nullptr);

    // 把 cfg 序列化为 txt 写入 path（覆盖同名文件；写出 version = kFormatVersion）。
    // 只按 role 写出匹配的载荷节（payload-role 守恒），保证能被 load 重新读回。
    bool save(const ShipConfig& cfg, const std::string& path, std::string* err = nullptr);

    // 当前文本格式版本（save 写出 / 模块定义文件头共用）
    int formatVersion();

    // 写出单个模块块（[module] + role 匹配的载荷节）。
    // 舰船 save 与模块定义文件（ModuleDefIO）共用，保证两种文件同源同格式。
    void writeModuleBlock(std::ostream& f, const ShipModule& m);

    // 按 prefabId 在候选目录中查找 "<id>.txt"，找不到返回空串。
    std::string findShipFile(const char* prefabId);

    // 材料名 → 指针（未知名返回 nullptr）。
    const Material* materialByName(const char* name);

}  // namespace ShipConfigIO
