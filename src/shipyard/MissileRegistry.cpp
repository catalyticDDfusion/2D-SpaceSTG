#include "MissileRegistry.h"
#include "ShipConfigIO.h"        // materialByName
#include "ValueParse.h"
#include <fstream>
#include <filesystem>
#include <algorithm>
#include <cstring>

// ============================================================
// MissileRegistry — 全局导弹类型表（data/missiles/*.txt）
// ============================================================
// 文件格式（与舰船 txt 同风格分节）：
//   [missile]              — 开始一个新弹种（必填 id）
//     id/name/dryMass/...   — MissileAmmoType 各字段
//   [missile.warhead]       — 战斗部定义（WarheadDef）
// 一个文件可含多个 [missile]。
// ============================================================

namespace {

const char* const kMissileDirs[] = {
    "data/missiles/",
    "assets/missiles/",
    "missiles/",
    "../data/missiles/",
    "../assets/missiles/",
};

const char* const kWarKindK[] = { "Kinetic", "Nuclear" };
const char* const kFuzeK[]    = { "Proximity", "Contact" };

template <size_t N>
bool matchEnum(const char* const (&t)[N], const std::string& s, int& out) {
    for (int i = 0; i < static_cast<int>(N); ++i)
        if (s == t[i]) { out = i; return true; }
    return false;
}

bool applyBody(MissileAmmoType& a, const std::string& k, const std::string& v) {
    using namespace ValueParse;
    if (k == "dryMass")         { float f; if (!parseFloat(v, f)) return false; a.dryMass_kg = f; return true; }
    if (k == "propellantMass")  { float f; if (!parseFloat(v, f)) return false; a.propellantMass_kg = f; return true; }
    if (k == "thrust")          { float f; if (!parseFloat(v, f)) return false; a.thrust_N = f; return true; }
    if (k == "exhaustVelocity") { float f; if (!parseFloat(v, f)) return false; a.exhaustVelocity_mps = f; return true; }
    if (k == "defaultFuze")     { int e; if (!matchEnum(kFuzeK, trim(v), e)) return false; a.defaultFuze = (FuzeMode)e; return true; }
    if (k == "defaultProxDist") { float f; if (!parseFloat(v, f)) return false; a.defaultProxDist = f; return true; }
    if (k == "defaultStandoff") { float f; if (!parseFloat(v, f)) return false; a.defaultStandoff = f; return true; }
    if (k == "bodyMaterial")    { const Material* m = ShipConfigIO::materialByName(trim(v).c_str()); if (!m) return false; a.bodyScheme = m; return true; }
    if (k == "bodyThickness")   { float f; if (!parseFloat(v, f)) return false; a.bodyThickness = f; return true; }
    if (k == "bodyLength")      { float f; if (!parseFloat(v, f)) return false; a.bodyLength = f; return true; }
    if (k == "bodyWidth")       { float f; if (!parseFloat(v, f)) return false; a.bodyWidth = f; return true; }
    if (k == "ammoPerShot")     { int i; if (!parseInt(v, i)) return false; a.ammoPerShot = i; return true; }
    if (k == "color")           { sf::Color c; if (!parseColor(v, c)) return false; a.color = c; return true; }
    return false;
}

bool applyWarhead(WarheadDef& w, const std::string& k, const std::string& v) {
    using namespace ValueParse;
    if (k == "kind")       { int e; if (!matchEnum(kWarKindK, trim(v), e)) return false; w.kind = (WarheadDef::Kind)e; return true; }
    if (k == "material")   { const Material* m = ShipConfigIO::materialByName(trim(v).c_str()); if (!m) return false; w.material = m; return true; }
    if (k == "radius")     { float f; if (!parseFloat(v, f)) return false; w.radius_m = f; return true; }
    if (k == "length")     { float f; if (!parseFloat(v, f)) return false; w.length_m = f; return true; }
    if (k == "yield")      { float f; if (!parseFloat(v, f)) return false; w.yield_J = f; return true; }
    if (k == "plasmaMass") { float f; if (!parseFloat(v, f)) return false; w.plasmaMass_kg = f; return true; }
    return false;
}

}  // namespace

MissileRegistry& MissileRegistry::instance() {
    static MissileRegistry inst;
    return inst;
}

// 驻留字符串 → 稳定 const char*（池进程级存活）
const char* MissileRegistry::intern(const std::string& s) {
    m_strings.emplace_back(s);
    return m_strings.back().c_str();
}

const MissileAmmoType* MissileRegistry::get(const char* id) {
    ensureLoaded();
    if (!id) return nullptr;
    auto& inst = instance();
    auto it = inst.m_byId.find(id);
    return it == inst.m_byId.end() ? nullptr : &it->second;
}

int MissileRegistry::ensureLoaded() {
    auto& inst = instance();
    if (inst.m_loaded) return static_cast<int>(inst.m_byId.size());
    inst.m_loaded = true;

    std::filesystem::path dir;
    for (const char* d : kMissileDirs)
        if (std::filesystem::exists(d)) { dir = d; break; }
    if (dir.empty()) return 0;

    std::vector<std::filesystem::path> files;
    for (auto& e : std::filesystem::directory_iterator(dir))
        if (e.is_regular_file() && e.path().extension() == ".txt")
            files.push_back(e.path());
    std::sort(files.begin(), files.end());

    for (const auto& file : files) {
        std::ifstream f(file);
        if (!f) continue;

        bool inMissile = false, inWarhead = false;
        std::string tmpId, tmpName;
        MissileAmmoType cur;

        auto commit = [&]() {
            if (!inMissile || tmpId.empty()) { inMissile = false; cur = MissileAmmoType{}; return; }
            cur.id   = inst.intern(tmpId);
            cur.name = tmpName.empty() ? nullptr : inst.intern(tmpName);
            std::string key = tmpId;
            inst.m_byId.emplace(key, cur);
            inst.m_idOrder.push_back(key);
            inMissile = false;
            cur = MissileAmmoType{};
        };

        std::string line;
        while (std::getline(f, line)) {
            std::string t = ValueParse::trim(line);
            if (t.empty() || t[0] == '#') continue;

            if (t[0] == '[') {
                size_t close = t.find(']');
                if (close == std::string::npos) continue;
                std::string name = t.substr(1, close - 1);
                if (name == "missile") { commit(); inMissile = true; inWarhead = false; tmpId.clear(); tmpName.clear(); }
                else if (name == "missile.warhead") inWarhead = inMissile;
                continue;
            }

            size_t eq = t.find('=');
            if (eq == std::string::npos) continue;
            std::string k = ValueParse::trim(t.substr(0, eq));
            std::string v = ValueParse::trim(t.substr(eq + 1));
            if (!inMissile) continue;
            if (inWarhead) { applyWarhead(cur.warheadDef, k, v); continue; }
            if (k == "id")   { tmpId = ValueParse::trim(v); continue; }
            if (k == "name") { ValueParse::parseString(v, tmpName); continue; }
            applyBody(cur, k, v);
        }
        commit();
    }

    return static_cast<int>(inst.m_byId.size());
}

const std::vector<std::string>& MissileRegistry::ids() {
    ensureLoaded();
    return instance().m_idOrder;
}
