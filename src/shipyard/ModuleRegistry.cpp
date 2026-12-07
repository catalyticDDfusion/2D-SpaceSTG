#include "ModuleRegistry.h"
#include "MissileRegistry.h"
#include <algorithm>
#include <filesystem>

// ============================================================
// ModuleRegistry — 模块定义表（data/modules/*.txt）
// ============================================================
// 挂载键取 [module] 的 id（必填；缺 id 的定义无法被引用 → 跳过）。文件名不参与身份。
// ============================================================

namespace {

const char* const kModuleDirs[] = {
    "data/modules/",
    "assets/modules/",
    "modules/",
    "../data/modules/",
    "../assets/modules/",
};

}  // namespace

ModuleRegistry& ModuleRegistry::instance() {
    static ModuleRegistry inst;
    return inst;
}

int ModuleRegistry::ensureLoaded() {
    auto& inst = instance();
    if (inst.m_loaded) return static_cast<int>(inst.m_byId.size());
    inst.m_loaded = true;

    std::filesystem::path dir;
    for (const char* d : kModuleDirs)
        if (std::filesystem::exists(d)) { dir = d; break; }
    if (dir.empty()) return 0;

    std::vector<std::filesystem::path> files;
    for (auto& e : std::filesystem::directory_iterator(dir))
        if (e.is_regular_file() && e.path().extension() == ".txt")
            files.push_back(e.path());
    std::sort(files.begin(), files.end());

    for (const auto& file : files) {
        Def def;
        std::string err;
        if (!ShipConfigIO::load(def.doc, file.string(), &err)) continue;
        if (def.doc.cfg.modules.empty()) continue;

        def.module = def.doc.cfg.modules.front();

        const char* idv = def.module.geom.id;
        if (!idv || !*idv) continue;
        const std::string key = idv;

        if (!def.module.geom.name || !*def.module.geom.name)
            def.module.geom.name = def.doc.strings.emplace_back(key).c_str();

        auto it = inst.m_byId.find(key);
        if (it == inst.m_byId.end()) inst.m_order.push_back(key);
        inst.m_byId[key] = std::move(def);   // 同 id → 后者覆盖（节点容器，地址稳定）
    }

    std::sort(inst.m_order.begin(), inst.m_order.end());
    return static_cast<int>(inst.m_byId.size());
}

const ShipModule* ModuleRegistry::get(const char* id) {
    if (!id || !*id) return nullptr;
    auto& inst = instance();
    inst.ensureLoaded();
    auto it = inst.m_byId.find(id);
    return it == inst.m_byId.end() ? nullptr : &it->second.module;
}

const std::vector<std::string>& ModuleRegistry::ids() {
    auto& inst = instance();
    inst.ensureLoaded();
    return inst.m_order;
}

const char* ModuleRegistry::displayName(size_t idx) {
    auto& inst = instance();
    inst.ensureLoaded();
    if (idx >= inst.m_order.size()) return "";
    auto it = inst.m_byId.find(inst.m_order[idx]);
    if (it == inst.m_byId.end()) return "";
    const char* nm = it->second.module.geom.name;   // ensureLoaded 已保证非空
    return nm ? nm : "";
}

void ModuleRegistry::reload() {
    auto& inst = instance();
    // ★ 旧定义不销毁：已解析的 ShipModule 持有指向 Def::doc.strings 的裸指针。
    //   只把整张表移入 retired，保留字符串生命周期；编辑器反复 reload 时内存会增长，
    //   但编辑会话结束后随注册表单例一起释放。
    if (!inst.m_byId.empty())  inst.m_retired.push_back(std::move(inst.m_byId));
    if (!inst.m_order.empty()) inst.m_retiredOrders.push_back(std::move(inst.m_order));
    inst.m_byId.clear();
    inst.m_order.clear();
    inst.m_loaded = false;
    inst.ensureLoaded();
}

// ============================================================
// resolve — 挂载实例 → 完整 ShipModule
// ============================================================
bool ModuleRegistry::resolve(ShipConfigIO::ShipDocument& doc,
                             const std::vector<ModuleMount>& mounts,
                             std::string* err) {
    if (mounts.size() != doc.cfg.modules.size()) {
        if (err) *err = "internal: mount count mismatch";
        return false;
    }

    for (size_t i = 0; i < mounts.size(); ++i) {
        ShipModule m;
        if (!resolveOne(m, mounts[i], err)) return false;
        doc.cfg.modules[i] = std::move(m);
    }
    return true;
}

// 单挂载解析：定义拷贝 + 实例覆盖。未指定的实例参数保留定义值（射界/长宽/初始备弹）。
// 弹架：实例槽整体替换定义的槽列表，且必须落在定义的候选清单内。
bool ModuleRegistry::resolveOne(ShipModule& out, const ModuleMount& mt, std::string* err) {
    const ShipModule* def = get(mt.defId.c_str());
    if (!def) {
        if (err) *err = "unknown module definition: '" + mt.defId + "'";
        return false;
    }

    ShipModule m = *def;
    m.geom.cx           = mt.cx;
    m.geom.cy           = mt.cy;
    m.geom.rotation_deg = mt.rotation_deg;
    m.mirror            = mt.mirror;

    if (mt.hasSize) { m.geom.hw = mt.hw; m.geom.hh = mt.hh; }

    switch (m.role) {
    case ModuleRole::Gun: {
        if (mt.hasArc) {
            m.gun.firingArcStart_deg = mt.arcStart_deg;
            m.gun.firingArcEnd_deg   = mt.arcEnd_deg;
        }
        for (size_t k = 0; k < mt.ammo.size() && k < m.gun.slots.size(); ++k)
            if (mt.ammo[k] >= 0) m.gun.slots[k].capacity = mt.ammo[k];
        break;
    }
    case ModuleRole::Ciws: {
        if (mt.hasArc) {
            m.ciws.firingArcStart_deg = mt.arcStart_deg;
            m.ciws.firingArcEnd_deg   = mt.arcEnd_deg;
        }
        if (!mt.ammo.empty() && mt.ammo[0] >= 0) m.ciws.capacity = mt.ammo[0];
        break;
    }
    case ModuleRole::RailLauncher: {
        if (mt.hasArc) {
            m.rail.firingArcStart_deg = mt.arcStart_deg;
            m.rail.firingArcEnd_deg   = mt.arcEnd_deg;
        }
        break;
    }
    case ModuleRole::Magazine: {
        if (def->magazine.candidates.empty()) {
            if (err) *err = "module '" + mt.defId + "': magazine has no candidates";
            return false;
        }
        m.magazine.slots.clear();
        for (const auto& ms : mt.mslots) {
            const MissileAmmoType* ammo = MissileRegistry::get(ms.missileId.c_str());
            if (!ammo) {
                if (err) *err = "module '" + mt.defId + "': unknown missile id '"
                                + ms.missileId + "'";
                return false;
            }
            bool inCand = false;
            for (const char* c : def->magazine.candidates)
                if (c && ms.missileId == c) { inCand = true; break; }
            if (!inCand) {
                if (err) *err = "module '" + mt.defId + "': missile '" + ms.missileId
                                + "' is not in its candidate list";
                return false;
            }
            MagazineDef::Slot s;
            s.missileId       = ammo->id;      // 注册表驻留 id（进程级存活）
            s.ammo            = *ammo;
            s.count           = ms.count < 0 ? 0 : ms.count;
            m.magazine.slots.push_back(std::move(s));
        }
        break;
    }
    case ModuleRole::VerticalLauncher: {
        // 装填表：实例槽整体替换定义表（有序；坑位布局在装配时按表重排）
        if (!mt.mslots.empty()) {
            m.vls.load.clear();
            for (const auto& ms : mt.mslots) {
                const MissileAmmoType* ammo = MissileRegistry::get(ms.missileId.c_str());
                if (!ammo) {
                    if (err) *err = "module '" + mt.defId + "': unknown missile id '"
                                    + ms.missileId + "'";
                    return false;
                }
                VlsLoadSlot s;
                s.missileId = ammo->id;    // 注册表驻留 id（进程级存活）
                s.ammo      = *ammo;
                s.count     = ms.count < 0 ? 0 : ms.count;
                m.vls.load.push_back(std::move(s));
            }
        }
        break;
    }
    case ModuleRole::Tank:
        m.tank.rack = mt.rack;
        break;
    default:
        break;   // Hull / Launcher / Engine / Nozzle：只有位置/朝向（+长宽）
    }

    out = std::move(m);
    return true;
}
