#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace aml2cml {

struct MacroInput {
    int64_t frame = 0;
    int button = 1; // 1 — прыжок, 2 — влево, 3 — вправо
    bool down = false;
    bool player2 = false;
};

struct Macro {
    double tps = 0.0;
    uint64_t seed = 0;
    std::vector<MacroInput> inputs;
};

uint32_t crc32(const uint8_t* data, size_t len);

// Чтение макросов AmelliaBot (.aml, версия 3) — порт src/lib/aml.ts.
// Заголовок: "AML" 03 | режим TPS | TPS | seed | число событий | range coder | CRC32
// Бросает std::runtime_error с теми же текстами ошибок, что и веб-версия.
Macro parseAml(const std::vector<uint8_t>& data);

} // namespace aml2cml
