#pragma once

#include <Geode/Geode.hpp>
#include <Geode/ui/ScrollLayer.hpp>

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace aml2cml {

// <save dir мода>/aml — сюда пользователь кидает .aml файлы.
// <save dir мода>/output — сюда пишутся .cml.
std::filesystem::path inputDir();
std::filesystem::path outputDir();
void ensureDirs();

struct ConvertResult {
    double tps = 0;
    int clicks = 0;
    int events = 0;
    int removed = 0;
    std::vector<std::string> writtenFiles;
};

// Конвертирует один файл по настройкам мода. Бросает std::runtime_error
// с человекочитаемым текстом при ошибке парсинга/записи.
ConvertResult convertAmlFile(std::filesystem::path const& amlPath);

struct AutoConvertResult {
    int converted = 0;
    int failed = 0;
    std::vector<std::string> convertedNames;
};

struct AutoloadNotice {
    std::string text;
    bool hasFailure = false;
};

// Сканирует inputDir и конвертит файлы, для которых .cml нет или он
// старше .aml (по mtime). Работает только при включённой настройке
// auto-convert. Итог для уведомления кладётся в очередь — забрать
// через takeAutoloadNotice(), когда появится сцена (главное меню).
AutoConvertResult autoConvertNewFiles();
std::optional<AutoloadNotice> takeAutoloadNotice();

class ConverterPopup : public geode::Popup {
public:
    static ConverterPopup* create();

private:
    bool init();

    void rebuildList();
    void convertOne(std::filesystem::path const& amlPath);
    void convertAll();

    geode::ScrollLayer* m_scroll = nullptr;
    std::vector<std::filesystem::path> m_files;
};

} // namespace aml2cml
