#include "ShipFileIO.h"
#include "../shipyard/ValueParse.h"
#include <filesystem>
#include <algorithm>

std::vector<std::string> ShipFileIO::scanShips(const char* dir) {
    std::vector<std::string> files;
    namespace fs = std::filesystem;
    if (fs::exists(dir) && fs::is_directory(dir)) {
        for (const auto& entry : fs::directory_iterator(dir)) {
            if (entry.is_regular_file() && entry.path().extension() == ".txt")
                files.push_back(entry.path().filename().string());
        }
    }
    std::sort(files.begin(), files.end());
    return files;
}

bool ShipFileIO::load(ShipConfigIO::ShipDocument& doc, const std::string& path, std::string* err) {
    return ShipConfigIO::load(doc, path, err);
}

bool ShipFileIO::save(const ShipConfig& cfg, const std::string& path, std::string* err) {
    return ShipConfigIO::save(cfg, path, err);
}

bool ShipFileIO::normalizeSaveName(const std::string& raw, std::string& out) {
    std::string name = ValueParse::trim(raw);

    // 去掉多余 ".txt" 后缀（"foo.txt" → "foo"；末尾无则保持）
    static const std::string kExt = ".txt";
    if (name.size() > kExt.size() &&
        name.compare(name.size() - kExt.size(), kExt.size(), kExt) == 0)
        name.erase(name.size() - kExt.size());

    // 拒绝空名 / 路径分隔符 / "." ".."（防止越出 data/ships 目录）
    if (name.empty() || name == "." ||
        name.find_first_of("/\\") != std::string::npos ||
        name.find("..") != std::string::npos)
        return false;

    out = name;
    return true;
}
