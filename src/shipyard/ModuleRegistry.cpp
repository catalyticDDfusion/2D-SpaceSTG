#include "ModuleRegistry.h"
#include "MissileRegistry.h"
#include <algorithm>
#include <filesystem>

// ============================================================
// ModuleRegistry — 模块定义表（data/modules/*.txt）
// ============================================================
// 每个定义文件 = 一个 [module] 块（ShipConfig 文本格式子集）→ 直接复用
// ShipConfigIO::load 解析（文件其余顶层字段取默认值，无副作用）。
// 挂载键取 [module] 的 id；缺失则回退文件名（去 .txt）。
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
        if (!ShipConfigIO::load(def.doc, file.string(), &err)) continue;   // 坏定义文件跳过
        if (def.doc.cfg.modules.empty()) continue;

        def.module = def.doc.cfg.modules.front();

        // 引用键 = id；缺 id 的旧定义回退文件名主干（v7 之前写出的文件）
        const char* idv = def.module.geom.id;
        std::string key = (idv && *idv) ? std::string(idv) : file.stem().string();
        if (key.empty()) continue;

        // ★ 回填：id/name 必须指向 def.doc.strings（deque → 地址稳定）。
        //   不回填 id 的话 geom.id 是 nullptr，会经 resolveOne 一路拷进舰船 cfg，
        //   下游按 id 查找的地方（挂载编辑器取定义、弹药架候选表）全部落空。
        if (!def.module.geom.id || !*def.module.geom.id)
            def.module.geom.id = def.doc.strings.emplace_back(key).c_str();
        // name 为空 → 回落 id，保证 displayName() 永远返回非空且指向文档池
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
    inst.m_byId.clear();
    inst.m_order.clear();
    inst.m_loaded = false;
    inst.ensureLoaded();
}

// ============================================================
// resolve — 挂载实例 → 完整 ShipModule
// ============================================================
// 定义拷贝 + 实例覆盖。未指定的实例参数保留定义值（射界/长宽/初始备弹）。
// 弹架：实例槽整体替换定义的槽列表，且必须落在定义的候选清单内。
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

    ShipModule m = *def;                 // 定义拷贝（含载荷与弹种表）
    m.geom.cx           = mt.cx;
    m.geom.cy           = mt.cy;
    m.geom.rotation_deg = mt.rotation_deg;

    // 储罐：长宽是实例参数（容量随几何推导）
    if (mt.hasSize) { m.geom.hw = mt.hw; m.geom.hh = mt.hh; }

    switch (m.role) {
    case ModuleRole::Gun: {
        if (mt.hasArc) {
            m.gun.firingArcStart_deg = mt.arcStart_deg;
            m.gun.firingArcEnd_deg   = mt.arcEnd_deg;
        }
        // 初始备弹：-1 = 满弹（保留定义 capacity）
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
            s.navGain         = ms.navGain;
            s.fuze            = ms.fuze;
            s.proxDist        = ms.proxDist;
            s.contactStandoff = ms.contactStandoff;
            m.magazine.slots.push_back(std::move(s));
        }
        break;
    }
    default:
        break;   // Hull / Launcher / Tank / Engine / Nozzle：只有位置/朝向（+长宽）
    }

    out = std::move(m);
    return true;
}
