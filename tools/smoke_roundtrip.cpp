// 一次性校验工具：舰船/模块定义的 加载→保存→再加载 往返一致性。
// 用法（cwd = build/）：  ../tools/smoke_roundtrip.exe
#include "../src/shipyard/ShipConfigIO.h"
#include "../src/shipyard/ModuleDefIO.h"
#include "../src/shipyard/ModuleRegistry.h"
#include "../src/shipyard/ValueParse.h"
#include <cstdio>
#include <string>

static std::string dump(const ShipModule& m) {
    std::string s;
    auto add = [&](const char* k, const std::string& v) { s += " " + std::string(k) + "=" + v; };
    add("id",   m.geom.id ? m.geom.id : "?");
    add("name", m.geom.name ? m.geom.name : "?");
    add("role", std::to_string(static_cast<int>(m.role)));
    add("cx", ValueParse::formatFloat(m.geom.cx));
    add("cy", ValueParse::formatFloat(m.geom.cy));
    add("rot", ValueParse::formatFloat(m.geom.rotation_deg));
    add("hw", ValueParse::formatFloat(m.geom.hw));
    add("hh", ValueParse::formatFloat(m.geom.hh));
    add("mat", std::to_string(reinterpret_cast<size_t>(m.geom.material)));
    switch (m.role) {
    case ModuleRole::Gun:
        add("arc", ValueParse::formatFloat(m.gun.firingArcStart_deg) + ".." +
                   ValueParse::formatFloat(m.gun.firingArcEnd_deg));
        for (const auto& sl : m.gun.slots)
            add("gunCap", std::to_string(sl.capacity) + ":" +
                          (sl.ammo.name ? sl.ammo.name : "?"));
        break;
    case ModuleRole::Ciws:
        add("arc", ValueParse::formatFloat(m.ciws.firingArcStart_deg) + ".." +
                   ValueParse::formatFloat(m.ciws.firingArcEnd_deg));
        add("cap", std::to_string(m.ciws.capacity));
        break;
    case ModuleRole::Magazine:
        for (const auto& sl : m.magazine.slots)
            add("slot", std::string(sl.missileId ? sl.missileId : "?") + ":" +
                        std::to_string(sl.count));
        for (const char* c : m.magazine.candidates) add("cand", c ? c : "?");
        break;
    case ModuleRole::Tank:
        add("fluid", std::to_string(static_cast<int>(m.tank.fluid)));
        add("prio", std::to_string(m.tank.priority));
        break;
    case ModuleRole::Engine:
        add("etype", std::to_string(static_cast<int>(m.engine.type)));
        add("thrust", ValueParse::formatFloat(m.engine.maxThrust_N));
        break;
    case ModuleRole::Launcher:
        add("cd", ValueParse::formatFloat(m.launcher.cooldown_s));
        break;
    default: break;
    }
    return s;
}

static int fail = 0;

int main() {
    // ── 1. 舰船往返 ──
    const char* ships[] = { "playerRemake", "enemy_gunship", "enemy_remake", "target" };
    for (const char* sh : ships) {
        std::string path = ShipConfigIO::findShipFile(sh);
        if (path.empty()) { std::printf("[FAIL] %s not found\n", sh); ++fail; continue; }

        ShipConfigIO::ShipDocument a, b;
        std::string err;
        if (!ShipConfigIO::load(a, path, &err)) {
            std::printf("[FAIL] %s load: %s\n", sh, err.c_str()); ++fail; continue;
        }
        const std::string tmp = std::string("tmp_rt_") + sh + ".txt";
        if (!ShipConfigIO::save(a.cfg, tmp, &err)) {
            std::printf("[FAIL] %s save: %s\n", sh, err.c_str()); ++fail; continue;
        }
        if (!ShipConfigIO::load(b, tmp, &err)) {
            std::printf("[FAIL] %s reload: %s\n", sh, err.c_str()); ++fail; continue;
        }
        if (a.cfg.modules.size() != b.cfg.modules.size()) {
            std::printf("[FAIL] %s module count %d -> %d\n", sh,
                        static_cast<int>(a.cfg.modules.size()),
                        static_cast<int>(b.cfg.modules.size()));
            ++fail; continue;
        }
        int bad = 0;
        for (size_t i = 0; i < a.cfg.modules.size(); ++i)
            if (dump(a.cfg.modules[i]) != dump(b.cfg.modules[i])) {
                std::printf("[DIFF] %s #%d\n   A:%s\n   B:%s\n", sh, static_cast<int>(i),
                            dump(a.cfg.modules[i]).c_str(), dump(b.cfg.modules[i]).c_str());
                ++bad;
            }
        std::printf("[%s] %-14s mounts=%d layers=%d%s\n", bad ? "FAIL" : " OK ",
                    sh, static_cast<int>(b.cfg.modules.size()),
                    static_cast<int>(b.cfg.layers.size()),
                    bad ? " (diff above)" : "");
        fail += bad;
    }

    // ── 2. 模块定义往返 ──
    for (const auto& n : ModuleRegistry::ids()) {
        const ShipModule* def = ModuleRegistry::get(n.c_str());
        if (!def) { std::printf("[FAIL] def %s missing\n", n.c_str()); ++fail; continue; }
        const std::string tmp = std::string("tmp_def_") + n + ".txt";
        std::string err;
        if (!ModuleDefIO::save(*def, tmp, &err)) {
            std::printf("[FAIL] def %s save: %s\n", n.c_str(), err.c_str()); ++fail; continue;
        }
        ShipModule m;
        ShipConfigIO::ShipDocument keep;
        if (!ModuleDefIO::load(m, keep, tmp, &err)) {
            std::printf("[FAIL] def %s reload: %s\n", n.c_str(), err.c_str()); ++fail; continue;
        }
        if (dump(*def) != dump(m)) {
            std::printf("[DIFF] def %s\n   A:%s\n   B:%s\n", n.c_str(),
                        dump(*def).c_str(), dump(m).c_str());
            ++fail;
        }
    }
    std::printf("defs round-trip: %d checked\n", static_cast<int>(ModuleRegistry::ids().size()));

    std::printf(fail ? "\nRESULT: %d FAILED\n" : "\nRESULT: all ok\n", fail);
    return fail ? 1 : 0;
}
