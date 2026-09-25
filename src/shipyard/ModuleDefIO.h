#pragma once
#include "ShipConfig.h"
#include "ShipConfigIO.h"
#include <string>
#include <vector>

// ============================================================
// ModuleDefIO — 模块定义文件 IO（data/modules/<显示名>.txt，纯函数无状态）
// ============================================================
// 定义文件 = 单个 [module] 块（ShipConfig 文本格式子集）。
//   * 读：复用 ShipConfigIO::load（文件其余顶层字段取默认值）
//   * 写：只写 version + 一个 [module] 块（ShipConfigIO::writeModuleBlock）
// 引用键 = 文件里的 [module] id（必填、唯一，改名/改文件名都不变）；
// 文件名 = 显示名 name 的落盘位置，只为便于人看，不参与任何解析。
// 与舰船文件的区别：定义里不写实例参数（cx/cy/rotation/射界/初始备弹/长宽）。
// ============================================================

namespace ModuleDefIO {

    // 扫描 dir 下所有 *.txt（升序；空目录返回空列表）。返回文件名（含扩展名）。
    std::vector<std::string> scan(const char* dir);

    // 加载单个定义 → m（失败时 err 描述；要求文件恰好含一个 [module] 块）。
    // 加载后由 fillIdentity 补齐 id/name。
    bool load(ShipModule& m, ShipConfigIO::ShipDocument& keepAlive,
              const std::string& path, std::string* err = nullptr);

    // 校验/补齐定义身份：id 必填（缺失即失败，不再回落文件名）；name 缺省 → id。
    // EditorSession::loadFromList 直接走 ShipConfigIO::load，因此也必须调这个。
    bool fillIdentity(ShipModule& m, ShipConfigIO::ShipDocument& doc,
                      const std::string& path, std::string* err = nullptr);

    // 读定义文件的显示名（文件列表用）；解析失败或名为空 → 空串（调用方回落文件名主干）
    std::string readName(const std::string& path);

    // 保存定义（覆盖同名文件）
    bool save(const ShipModule& m, const std::string& path, std::string* err = nullptr);

    // 显示名 → 文件路径（"data/modules/<净化后的显示名>.txt"）；净化后不可用返回空串
    std::string pathForName(const std::string& name);

}  // namespace ModuleDefIO
