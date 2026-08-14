// 临时往返测试：种子 → txt → load → re-save，比较字节一致。
// 编译（从仓库根）：
//   g++ -std=c++17 -I src -I SFML-3.1.0/include tools/ship_io_test.cpp src/shipyard/ShipConfigIO.cpp -o /tmp/shipio_test
#include "../src/shipyard/ShipConfigIO.h"
#include <iostream>
#include <fstream>
#include <sstream>

static std::string readAll(const std::string& p) {
    std::ifstream f(p, std::ios::binary);
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

int main() {
    std::string err;
    if (!ShipConfigIO::exportPrefabs("data/ships", &err)) {
        std::cout << "[EXPORT FAIL] " << err << "\n";
        return 1;
    }

    int fails = 0;
    const char* ids[] = { "player_standard", "enemy_standard" };
    for (const char* id : ids) {
        std::string p1 = std::string("data/ships/") + id + ".txt";
        std::string p2 = std::string("data/ships/") + id + ".rt.txt";

        ShipConfigIO::ShipDocument doc;
        if (!ShipConfigIO::load(doc, p1, &err)) {
            std::cout << "[LOAD FAIL] " << id << ": " << err << "\n";
            ++fails;
            continue;
        }
        if (!ShipConfigIO::save(doc.cfg, p2, &err)) {
            std::cout << "[RESAVE FAIL] " << id << ": " << err << "\n";
            ++fails;
            continue;
        }

        std::string a = readAll(p1), b = readAll(p2);
        if (a == b) {
            std::cout << "[OK] " << id << " roundtrip identical (" << a.size() << " bytes)\n";
        } else {
            std::cout << "[MISMATCH] " << id << " re-save differs from original\n";
            ++fails;
        }

        // 结构抽查
        std::cout << "    layers=" << doc.cfg.layers.size()
                  << " modules=" << doc.cfg.modules.size()
                  << " prefabId=" << (doc.cfg.prefabId ? doc.cfg.prefabId : "(null)")
                  << " name=" << (doc.cfg.name ? doc.cfg.name : "(null)") << "\n";
    }
    return fails ? 1 : 0;
}
