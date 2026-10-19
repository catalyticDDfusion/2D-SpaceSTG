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

    std::vector<std::string> scan(const char* dir);

    bool load(ShipModule& m, ShipConfigIO::ShipDocument& keepAlive,
              const std::string& path, std::string* err = nullptr);

    // 校验/补齐定义身份：id 必填（缺失即失败，不再回落文件名）；name 缺省 → id。
    // EditorSession::loadFromList 直接走 ShipConfigIO::load，因此也必须调这个。
    bool fillIdentity(ShipModule& m, ShipConfigIO::ShipDocument& doc,
                      const std::string& path, std::string* err = nullptr);

    std::string readName(const std::string& path);

    bool save(const ShipModule& m, const std::string& path, std::string* err = nullptr);

    std::string pathForName(const std::string& name);

}  // namespace ModuleDefIO
