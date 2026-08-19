#pragma once
#include "../shipyard/ShipConfig.h"
#include "../shipyard/ShipConfigIO.h"
#include <string>
#include <vector>

// ============================================================
// ShipFileIO — 舰船编辑器的文件 IO（纯函数，无 UI 无状态）
// ============================================================
// states/EditorState 不再直接碰文件系统 / ShipConfigIO：
// 文件扫描、加载、保存、保存名校验全部收拢在这里。
// ============================================================

namespace ShipFileIO {

    // 扫描 dir 下所有 *.txt 文件名（升序；空目录返回空列表）
    std::vector<std::string> scanShips(const char* dir);

    // 从 path 加载舰船文档（等价 ShipConfigIO::load；失败时 err 描述）
    bool load(ShipConfigIO::ShipDocument& doc, const std::string& path, std::string* err = nullptr);

    // 序列化 cfg 写盘（等价 ShipConfigIO::save；失败时 err 描述）
    bool save(const ShipConfig& cfg, const std::string& path, std::string* err = nullptr);

    // Save As 文件名规范化 + 校验：去 .txt 后缀、拒空名/路径分隔符/".."
    // 返回 false 时 out 无意义（调用方保持弹窗打开）。
    bool normalizeSaveName(const std::string& raw, std::string& out);

}  // namespace ShipFileIO
