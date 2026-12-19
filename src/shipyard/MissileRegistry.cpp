#include "MissileRegistry.h"
#include "ShipConfigIO.h"        // materialByName
#include "ValueParse.h"
#include <fstream>
#include <filesystem>
#include <algorithm>
#include <cstdio>

// ============================================================
// MissileRegistry — 全局导弹类型表（data/missiles/*.txt）
// ============================================================
// 文件格式（与舰船 txt 同风格分节）：
//   [missile]              — 开始一个新弹种（必填 id）
//     id/name/dryMass/...   — MissileAmmoType 各字段
//     role = 任务:优先级,... — 使用建议：声明了才会被该任务选中（未声明 = 不可选）
//     navGain/fuze/proxDist — 弹体表现参数（发射后由弹自读，船不覆盖）
//     rcsAngAccel            — 虚拟 RCS 最大角加速度 (deg/s²)，必填；缺失/非法 → 跳过该弹种
//     sideThrust             — 侧推推力 (N)；-1 = 无侧推（普通 nagv 逻辑），必填
//     warhead = "名字"       — 弹头（引用硬编码表 Warheads；不写 = 无弹头）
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

bool applyRole(MissileAmmoType& a, const std::string& v) {
    using namespace ValueParse;
    size_t pos = 0;
    while (pos <= v.size()) {
        const size_t comma = v.find(',', pos);
        const std::string item = trim(v.substr(
            pos, comma == std::string::npos ? std::string::npos : comma - pos));
        if (!item.empty()) {
            const size_t colon = item.find(':');
            const std::string name = trim(item.substr(0, colon));
            int prio = 1;
            if (colon != std::string::npos) {
                if (!parseInt(item.substr(colon + 1), prio)) return false;
            }
            if (prio < 1) return false;

            Mission m;
            if      (name == "AntiShip")    m = Mission::AntiShip;
            else if (name == "AntiMissile") m = Mission::AntiMissile;
            else return false;

            bool replaced = false;
            for (auto& r : a.roles)
                if (r.mission == m) { r.priority = prio; replaced = true; break; }
            if (!replaced) a.roles.push_back({m, prio});
        }
        if (comma == std::string::npos) break;
        pos = comma + 1;
    }
    return true;
}

bool applyBody(MissileAmmoType& a, const std::string& k, const std::string& v) {
    using namespace ValueParse;
    if (k == "dryMass")         { float f; if (!parseFloat(v, f)) return false; a.dryMass_kg = f; return true; }
    if (k == "propellantMass")  { float f; if (!parseFloat(v, f)) return false; a.propellantMass_kg = f; return true; }
    if (k == "thrust")          { float f; if (!parseFloat(v, f)) return false; a.thrust_N = f; return true; }
    if (k == "exhaustVelocity") { float f; if (!parseFloat(v, f)) return false; a.exhaustVelocity_mps = f; return true; }
    if (k == "bodyMaterial")    { const Material* m = ShipConfigIO::materialByName(trim(v).c_str()); if (!m) return false; a.bodyScheme = m; return true; }
    if (k == "bodyThickness")   { float f; if (!parseFloat(v, f)) return false; a.bodyThickness = f; return true; }
    if (k == "bodyLength")      { float f; if (!parseFloat(v, f)) return false; a.bodyLength = f; return true; }
    if (k == "bodyWidth")       { float f; if (!parseFloat(v, f)) return false; a.bodyWidth = f; return true; }
    if (k == "ammoPerShot")     { int i; if (!parseInt(v, i)) return false; a.ammoPerShot = i; return true; }
    if (k == "color")           { sf::Color c; if (!parseColor(v, c)) return false; a.color = c; return true; }

    if (k == "role")            return applyRole(a, v);

    if (k == "navGain")         { float f; if (!parseFloat(v, f)) return false; a.navGain = f; return true; }
    if (k == "rcsAngAccel")     { float f; if (!parseFloat(v, f)) return false; a.rcsAngAccel_dps2 = f; return true; }
    if (k == "sideThrust")      { float f; if (!parseFloat(v, f)) return false; a.sideThrust_N = f; return true; }
    if (k == "proxDist")        { float f; if (!parseFloat(v, f)) return false; a.proxDist = f; return true; }
    if (k == "fuze") {
        const std::string s = trim(v);
        if      (s == "Proximity") a.fuze = FuzeMode::Proximity;
        else if (s == "Contact")   a.fuze = FuzeMode::Contact;
        else return false;
        return true;
    }
    return false;
}

}  // namespace

MissileRegistry& MissileRegistry::instance() {
    static MissileRegistry inst;
    return inst;
}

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

    struct Pending {
        MissileAmmoType ammo;
        std::string id;
        std::string name;
        std::filesystem::path source;
    };
    std::vector<Pending> pending;

    for (const auto& file : files) {
        std::ifstream f(file);
        if (!f) continue;

        bool inMissile = false;
        bool sawRcs = false;
        bool badRcs = false;
        bool sawSide = false;
        bool badSide = false;
        std::string tmpId, tmpName;
        MissileAmmoType cur;

        auto commit = [&]() {
            if (!inMissile || tmpId.empty()) { inMissile = false; cur = MissileAmmoType{}; return; }
            if (!sawRcs || badRcs || !sawSide || badSide) {
                std::fprintf(stderr,
                    "[MissileRegistry] %s: '%s' missing/invalid rcsAngAccel or sideThrust; skipped\n",
                    file.string().c_str(), tmpId.c_str());
                inMissile = false;
                cur = MissileAmmoType{};
                return;
            }
            Pending p;
            p.ammo   = std::move(cur);
            p.id     = std::move(tmpId);
            p.name   = std::move(tmpName);
            p.source = file;
            pending.push_back(std::move(p));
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
                if (name == "missile") { commit(); inMissile = true; sawRcs = false; badRcs = false; sawSide = false; badSide = false; tmpId.clear(); tmpName.clear(); }
                continue;
            }

            size_t eq = t.find('=');
            if (eq == std::string::npos) continue;
            std::string k = ValueParse::trim(t.substr(0, eq));
            std::string v = ValueParse::trim(t.substr(eq + 1));
            if (!inMissile) continue;
            if (k == "id")   { tmpId = ValueParse::trim(v); continue; }
            if (k == "name") { ValueParse::parseString(v, tmpName); continue; }
            if (k == "warhead") {   // 弹头名 → 硬编码表项（未知名忽略）
                std::string w;
                if (!ValueParse::parseString(v, w)) continue;
                if (const WarheadDef* def = Warheads::byName(w.c_str()))
                    cur.warheadId = def->name;   // 表内驻留字面量（进程级稳定）
                continue;
            }
            if (k == "rcsAngAccel") {
                sawRcs = true;
                if (!applyBody(cur, k, v)) badRcs = true;
                continue;
            }
            if (k == "sideThrust") {
                sawSide = true;
                if (!applyBody(cur, k, v)) badSide = true;
                continue;
            }
            applyBody(cur, k, v);
        }
        commit();
    }

    // 声明 id 占最高优先级；重复 id 的文件以文件名主干生成稳定的唯一键。
    // 所有声明 id 预先登记，派生键不会抢走任何文件声明的身份。
    std::unordered_map<std::string, int> declaredIds;
    for (const Pending& p : pending) declaredIds.emplace(p.id, 1);
    std::unordered_map<std::string, int> usedIds;
    for (Pending& p : pending) {
        std::string key = p.id;
        if (!usedIds.emplace(key, 1).second) {
            // 优先拿显示名当派生键（避免依赖文件系统编码），冲突再退回文件名主干。
            std::string base = p.name.empty() ? std::string() : p.name;
            if (base == key) base.clear();
            if (base.empty()) base = p.source.stem().string();
            if (base.empty() || base == key) base = key + "_copy";
            key = base;
            if (declaredIds.count(key) || usedIds.count(key)) {
                for (int n = 2; ; ++n) {
                    key = base + "_" + std::to_string(n);
                    if (!declaredIds.count(key) && !usedIds.count(key)) break;
                }
            }
            usedIds.emplace(key, 1);
            std::fprintf(stderr,
                "[MissileRegistry] duplicate id '%s' in %s; using '%s'\n",
                p.id.c_str(), p.source.string().c_str(), key.c_str());
        }
        p.ammo.id   = inst.intern(key);
        p.ammo.name = p.name.empty() ? nullptr : inst.intern(p.name);
        std::string mapKey = key;
        inst.m_byId.emplace(std::move(mapKey), std::move(p.ammo));
        inst.m_idOrder.push_back(std::move(key));
    }

    return static_cast<int>(inst.m_byId.size());
}

const std::vector<std::string>& MissileRegistry::ids() {
    ensureLoaded();
    return instance().m_idOrder;
}

void MissileRegistry::reload() {
    auto& inst = instance();
    // 旧顺序表的 c_str() 被模块候选清单引用；移入 retired 保活，字符串池只增不删。
    if (!inst.m_idOrder.empty())
        inst.m_retiredOrders.push_back(std::move(inst.m_idOrder));
    inst.m_idOrder.clear();
    inst.m_byId.clear();
    inst.m_loaded = false;
    inst.ensureLoaded();
}
