// 一次性校验工具：加载 4 个舰船文件 + 全部模块定义，打印解析结果。
// 用法（cwd = build/）：  ../tools/smoke_load.exe
#include "../src/shipyard/ShipConfigIO.h"
#include "../src/shipyard/ModuleRegistry.h"
#include "../src/shipyard/MissileRegistry.h"
#include <cstdio>
#include <string>

static const char* roleName(ModuleRole r) {
    switch (r) {
    case ModuleRole::Hull: return "Hull";
    case ModuleRole::Gun: return "Gun";
    case ModuleRole::Launcher: return "Launcher";
    case ModuleRole::Magazine: return "Magazine";
    case ModuleRole::Ciws: return "Ciws";
    case ModuleRole::Tank: return "Tank";
    case ModuleRole::Engine: return "Engine";
    case ModuleRole::Nozzle: return "Nozzle";
    }
    return "?";
}

int main() {
    const auto& ids = ModuleRegistry::ids();
    std::printf("module defs: %d\n", static_cast<int>(ids.size()));
    for (size_t i = 0; i < ids.size(); ++i) {
        const ShipModule* d = ModuleRegistry::get(ids[i].c_str());
        std::printf("  id=%-24s name=%-20s %s\n", ids[i].c_str(),
                    d && d->geom.name ? d->geom.name : "-",
                    d ? roleName(d->role) : "MISSING");
    }

    const char* ships[] = { "playerRemake", "enemy_gunship", "enemy_remake", "target" };
    int bad = 0;
    for (const char* s : ships) {
        std::string path = ShipConfigIO::findShipFile(s);
        if (path.empty()) { std::printf("[FAIL] %s: file not found\n", s); ++bad; continue; }
        ShipConfigIO::ShipDocument doc;
        std::string err;
        if (!ShipConfigIO::load(doc, path, &err)) {
            std::printf("[FAIL] %s: %s\n", s, err.c_str());
            ++bad;
            continue;
        }
        std::printf("[ OK ] %-14s layers=%d modules=%d\n", s,
                    static_cast<int>(doc.cfg.layers.size()),
                    static_cast<int>(doc.cfg.modules.size()));
        for (const auto& m : doc.cfg.modules) {
            std::printf("        %-24s (id=%-22s) %-8s cx=%g cy=%g rot=%g",
                        m.geom.name ? m.geom.name : "(null)",
                        m.geom.id ? m.geom.id : "(null)",
                        roleName(m.role), m.geom.cx, m.geom.cy, m.geom.rotation_deg);
            if (m.role == ModuleRole::Gun)
                std::printf(" arc=%g..%g slots=%d cap0=%d", m.gun.firingArcStart_deg,
                            m.gun.firingArcEnd_deg, static_cast<int>(m.gun.slots.size()),
                            m.gun.slots.empty() ? -1 : m.gun.slots[0].capacity);
            if (m.role == ModuleRole::Ciws)
                std::printf(" arc=%g..%g cap=%d", m.ciws.firingArcStart_deg,
                            m.ciws.firingArcEnd_deg, m.ciws.capacity);
            if (m.role == ModuleRole::Magazine) {
                std::printf(" cand=%d slots:", static_cast<int>(m.magazine.candidates.size()));
                for (const auto& sl : m.magazine.slots)
                    std::printf(" %s=%d", sl.missileId ? sl.missileId : "?", sl.count);
            }
            if (m.role == ModuleRole::Tank)
                std::printf(" hw=%g hh=%g fluid=%d", m.geom.hw, m.geom.hh,
                            static_cast<int>(m.tank.fluid));
            std::printf("\n");
        }
    }
    std::printf(bad ? "\nRESULT: %d FAILED\n" : "\nRESULT: all ok\n", bad);
    return bad ? 1 : 0;
}
