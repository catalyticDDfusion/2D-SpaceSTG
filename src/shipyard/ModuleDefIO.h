#pragma once
#include "ShipConfig.h"
#include "ShipConfigIO.h"
#include <string>
#include <vector>

// ============================================================
// ModuleDefIO — 模块定义文件 IO（data/modules/<id>.txt，纯函数无状态）
// ============================================================
// 定义文件 = 单个 [module] 块（ShipConfig 文本格式子集）。
//   * 读：复用 ShipConfigIO::load（文件其余顶层字段取默认值）
//   * 写：只写 version + 一个 [module] 块（ShipConfigIO::writeModuleBlock）
// 文件名主干 = 定义的 id（稳定引用键）；[module] name 只是显示标签，与文件名无关。
// 与舰船文件的区别：定义里不写实例参数（cx/cy/rotation/射界/初始备弹/长宽）。
// ============================================================

namespace ModuleDefIO {

    // 扫描 dir 下所有 *.txt（升序；空目录返回空列表）。返回文件名（含扩展名）。
    std::vector<std::string> scan(const char* dir);

    // 加载单个定义 → m（失败时 err 描述；要求文件恰好含一个 [module] 块）。
    // 加载后由 fillIdentity 补齐 id/name。
    bool load(ShipModule& m, ShipConfigIO::ShipDocument& keepAlive,
              const std::string& path, std::string* err = nullptr);

    // 补齐定义身份：id 缺省 → path 的文件名主干；name 缺省 → id（结果驻留进 doc.strings）。
    // EditorSession::loadFromList 直接走 ShipConfigIO::load，因此也必须调这个。
    bool fillIdentity(ShipModule& m, ShipConfigIO::ShipDocument& doc,
                      const std::string& path, std::string* err = nullptr);

    // 读定义文件的显示名（文件列表用）；解析失败或名为空 → 空串（调用方回落文件名主干）
    std::string readName(const std::string& path);

    // 保存定义（覆盖同名文件）
    bool save(const ShipModule& m, const std::string& path, std::string* err = nullptr);

    // 定义 id → 文件路径（"data/modules/<id>.txt"）；id 为空或含路径分隔符返回空串
    std::string pathFor(const std::string& id);

}  // namespace ModuleDefIO
