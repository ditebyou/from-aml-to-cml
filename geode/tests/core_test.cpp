// Тестовый харнесс C++ ядра (без Geode/GD): собирается обычным g++.
// Использование:
//   core_test parse <file.aml>   — печатает "tps=.. seed=.. count=.." и строки событий
//   core_test cmlbody            — тело .cml для канонического набора в бинарном виде
//   core_test cmlfile            — полный .cml файл
//   core_test gdr                — .gdr.json для канонического набора
// Полный прогон всех проверок: python3 geode/tests/check_core.py
#include <cstdio>
#include <fstream>
#include <iostream>
#include <vector>

#include "core/aml.hpp"
#include "core/convert.hpp"

using namespace aml2cml;

namespace {

// Канонический набор входных данных. Должен совпадать с ген_ref в истории
// (fixtures/ts_cml_body.bin и ts_gdr.json получены из TS с этим же списком).
Macro fixedMacro() {
    Macro m;
    m.tps = 240;
    m.seed = 0;
    m.inputs = {
        {0, 1, true, false},
        {10, 1, false, false},
        {11, 1, true, false},
        {11, 1, false, false},
        {12, 1, false, false}, // висячее отпускание — чистится
        {25, 3, true, false},
        {40, 3, false, false},
        {41, 2, true, true},
        {100, 2, false, true},
        {100, 1, true, true},
        {101, 1, false, true},
    };
    return m;
}

std::vector<MacroInput> fixedPrepared() {
    ConvertOptions opts;
    opts.offset = 1;
    opts.cleanReleases = true;
    opts.author = "tester";
    return prepareInputs(fixedMacro(), opts).inputs;
}

void writeBinary(const std::vector<uint8_t>& data) {
    fwrite(data.data(), 1, data.size(), stdout);
}

int cmdParse(const char* path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        std::cerr << "ERROR: cannot open file\n";
        return 1;
    }
    std::vector<uint8_t> data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    try {
        Macro m = parseAml(data);
        std::cout << "tps=" << m.tps << " seed=" << m.seed << " count=" << m.inputs.size() << "\n";
        for (const auto& i : m.inputs) {
            std::cout << i.frame << "," << i.button << "," << (i.down ? 1 : 0) << "," << (i.player2 ? 1 : 0)
                      << "\n";
        }
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "ERROR: " << e.what() << "\n";
        return 1;
    }
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cerr << "usage: core_test <parse <file>|cmlbody|cmlfile|gdr>\n";
        return 2;
    }
    std::string cmd = argv[1];
    if (cmd == "parse") {
        if (argc < 3) return 2;
        return cmdParse(argv[2]);
    }
    if (cmd == "cmlbody") {
        writeBinary(buildCmlBody(fixedPrepared(), 240, "testlevel", "tester"));
        return 0;
    }
    if (cmd == "cmlfile") {
        writeBinary(buildCmlFile(fixedPrepared(), 240, "testlevel", "tester"));
        return 0;
    }
    if (cmd == "gdr") {
        std::cout << buildGdrJson(fixedPrepared(), 240, "testlevel", "tester") << "\n";
        return 0;
    }
    std::cerr << "unknown subcommand: " << cmd << "\n";
    return 2;
}
