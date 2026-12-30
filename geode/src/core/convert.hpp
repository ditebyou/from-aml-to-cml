#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "aml.hpp"

namespace aml2cml {

struct ConvertOptions {
    int64_t offset = 1;       // сдвиг кадров: xdBot считает на 1 больше, чем AmelliaBot
    bool cleanReleases = true; // убирать отпускания кнопок, которые никто не нажимал
    std::string author;
};

struct PreparedInputs {
    std::vector<MacroInput> inputs;
    int removed = 0;
};

PreparedInputs prepareInputs(const Macro& macro, const ConvertOptions& options);

// ---------- .cml версии 7 (xdBot Nako) ----------

// Тело .cml без заголовка и gzip-обёртки — байт-в-байт как buildCmlBody в TS.
std::vector<uint8_t> buildCmlBody(const std::vector<MacroInput>& inputs, double tps,
                                  const std::string& name, const std::string& author);

// Полный файл .cml: заголовок + gzip. В отличие от веб-версии (CompressionStream)
// здесь gzip пишется stored-блоками DEFLATE без zlib: xdBot распакует всё равно,
// а зависимость от внешней либы в моде не нужна.
std::vector<uint8_t> buildCmlFile(const std::vector<MacroInput>& inputs, double tps,
                                  const std::string& name, const std::string& author);

// ---------- запасной вариант: .gdr.json ----------

std::string buildGdrJson(const std::vector<MacroInput>& inputs, double tps,
                         const std::string& name, const std::string& author);

} // namespace aml2cml
