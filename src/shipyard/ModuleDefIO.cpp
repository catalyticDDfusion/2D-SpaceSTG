#include "ModuleDefIO.h"
#include <algorithm>
#include <filesystem>
#include <fstream>

// ============================================================
// ModuleDefIO — 模块定义文件 IO
// ============================================================

namespace {

const char* const kDefaultDir = "data/modules/";

// id 直接当文件名用，必须挡掉路径分隔符 / 上级引用。
// 规则与 ShipFileIO::normalizeSaveName 一致（那边在 src/editor，shipyard 不宜反向依赖）。
bool isSafeId(const std::string& id) {
    return !id.empty() && id != "." &&
           id.find_first_of("/\\") == std::string::npos &&
           id.find("..") == std::string::npos;
}

}  // namespace

namespace ModuleDefIO {

std::vector<std::string> scan(const char* dir) {
    std::vector<std::string> out;
    std::error_code ec;
    if (!std::filesystem::exists(dir, ec)) return out;
    for (auto& e : std::filesystem::directory_iterator(dir, ec)) {
        if (!e.is_regular_file()) continue;
        if (e.path().extension() != ".txt") continue;
        out.push_back(e.path().filename().string());
    }
    std::sort(out.begin(), out.end());
    return out;
}

bool fillIdentity(ShipModule& m, ShipConfigIO::ShipDocument& doc,
                  const std::string& path, std::string* err) {
    (void)doc;   // 仅为调用方保持签名（字符串池已由 ShipConfigIO::load 填好）
    // id = 稳定引用键，必须写在文件里；文件名只是显示名的落盘位置，不再回落。
    if (!m.geom.id || !*m.geom.id) {
        if (err) *err = "definition has no id: " + path;
        return false;
    }
    // 显示名缺省 → 回落 id（name 可自由留空，UI 各处都按这个规则兜底）
    if (!m.geom.name || !*m.geom.name) m.geom.name = m.geom.id;
    return true;
}

bool load(ShipModule& m, ShipConfigIO::ShipDocument& keepAlive,
          const std::string& path, std::string* err) {
    if (!ShipConfigIO::load(keepAlive, path, err)) return false;
    if (keepAlive.cfg.modules.size() != 1) {
        if (err) *err = "definition file must contain exactly one [module] block: " + path;
        return false;
    }
    m = keepAlive.cfg.modules.front();
    return fillIdentity(m, keepAlive, path, err);
}

std::string readName(const std::string& path) {
    // 不走 ModuleRegistry：目录可能刚被改过而注册表还是旧的（openFileList 不 reload）。
    ShipConfigIO::ShipDocument doc;
    std::string err;
    if (!ShipConfigIO::load(doc, path, &err)) return "";
    if (doc.cfg.modules.empty()) return "";
    const char* nm = doc.cfg.modules.front().geom.name;
    return (nm && *nm) ? std::string(nm) : std::string();
}

bool save(const ShipModule& m, const std::string& path, std::string* err) {
    // 只校验 id：id == 文件名 == 稳定引用键。name 是显示标签，允许为空。
    if (!m.geom.id || !*m.geom.id) {
        if (err) *err = "module has no id";
        return false;
    }
    std::ofstream f(path);
    if (!f) { if (err) *err = "cannot open for write: " + path; return false; }

    f << "# Space STG module definition (written by ModuleDefIO::save)\n";
    f << "version = " << ShipConfigIO::formatVersion() << "\n";
    ShipConfigIO::writeModuleBlock(f, m);
    return static_cast<bool>(f);
}

std::string pathForName(const std::string& name) {
    // 显示名 → 文件名主干：丢掉路径分隔符与 Windows 非法字符，去掉首尾空白与结尾的点。
    static const std::string kIllegal = "/\\:*?\"<>|";
    std::string stem;
    for (char ch : name) {
        const unsigned char u = static_cast<unsigned char>(ch);
        if (u < 0x20 || kIllegal.find(ch) != std::string::npos) continue;
        stem += ch;
    }
    while (!stem.empty() && (stem.front() == ' ' || stem.front() == '.')) stem.erase(stem.begin());
    while (!stem.empty() && (stem.back() == ' ' || stem.back() == '.')) stem.pop_back();
    if (stem.empty()) stem = "module";
    if (!isSafeId(stem)) return "";
    return std::string(kDefaultDir) + stem + ".txt";
}

}  // namespace ModuleDefIO
