#include "ConverterPopup.hpp"

#include <Geode/ui/NineSlice.hpp>

#include <algorithm>
#include <charconv>
#include <fstream>

#include "../core/aml.hpp"
#include "../core/convert.hpp"

using namespace geode::prelude;

namespace aml2cml {
namespace {

constexpr float kPopupWidth = 460.f;
constexpr float kPopupHeight = 268.f;
constexpr float kListWidth = 404.f;
constexpr float kListHeight = 104.f;
constexpr float kRowWidth = 392.f;
constexpr float kRowHeight = 30.f;
constexpr float kRowGap = 4.f;
constexpr float kCenterX = 230.f;

std::string formatTps(double value) {
    char buf[64];
    auto result = std::to_chars(buf, buf + sizeof(buf), value);
    return std::string(buf, result.ptr);
}

std::string lowerExt(std::filesystem::path const& path) {
    std::string ext = path.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return std::tolower(c); });
    return ext;
}

std::string truncateName(std::string name, size_t maxLen = 36) {
    if (name.size() <= maxLen) return name;
    return name.substr(0, maxLen - 3) + "...";
}

std::vector<std::filesystem::path> scanAmlFiles() {
    std::vector<std::filesystem::path> files;
    std::error_code ec;
    for (auto const& entry : std::filesystem::directory_iterator(inputDir(), ec)) {
        if (entry.is_regular_file() && lowerExt(entry.path()) == ".aml") {
            files.push_back(entry.path());
        }
    }
    std::sort(files.begin(), files.end(), [](auto const& a, auto const& b) {
        return a.filename().string() < b.filename().string();
    });
    return files;
}

bool writeBinary(std::filesystem::path const& path, std::vector<uint8_t> const& data) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
    return static_cast<bool>(out);
}


void showAlert(std::string const& title, std::string const& text) {
    if (auto* alert = FLAlertLayer::create(title.c_str(), text.c_str(), "OK")) {
        alert->show();
    }
}

Label* addLabel(CCNode* parent, std::string const& id, std::string const& text, float scale,
                ccColor3B color, CCPoint position, CCPoint anchor = {0.5f, 0.5f}) {
    auto* label = Label::create(text, "bigFont.fnt");
    if (!label) return nullptr;
    label->setID(id);
    label->setScale(scale);
    label->setColor(color);
    label->setAnchorPoint(anchor);
    label->setPosition(position);
    parent->addChild(label);
    return label;
}

} // namespace

std::filesystem::path inputDir() {
    return Mod::get()->getSaveDir() / "aml";
}

std::filesystem::path outputDir() {
    return Mod::get()->getSaveDir() / "output";
}

void ensureDirs() {
    std::error_code ec;
    std::filesystem::create_directories(inputDir(), ec);
    std::filesystem::create_directories(outputDir(), ec);
}

ConvertResult convertAmlFile(std::filesystem::path const& amlPath) {

    std::ifstream in(amlPath, std::ios::binary);
    if (!in) throw std::runtime_error("Cannot open file: " + amlPath.filename().string());
    std::vector<uint8_t> data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());

    Macro macro = parseAml(data);

    ConvertOptions opts;
    opts.offset = Mod::get()->getSettingValue<int64_t>("frame-offset");
    opts.cleanReleases = Mod::get()->getSettingValue<bool>("clean-releases");
    opts.author = Mod::get()->getSettingValue<std::string>("author");

    PreparedInputs prepared = prepareInputs(macro, opts);
    ensureDirs();

    std::string stem = amlPath.stem().string();
    ConvertResult result;
    result.tps = macro.tps;
    result.removed = prepared.removed;
    result.events = static_cast<int>(prepared.inputs.size());
    for (auto const& input : prepared.inputs) {
        if (input.down) result.clicks++;
    }

    auto outPath = outputDir() / (stem + ".cml");
    if (!writeBinary(outPath, buildCmlFile(prepared.inputs, macro.tps, stem, opts.author))) {
        throw std::runtime_error("Cannot write: " + outPath.filename().string());
    }
    result.writtenFiles.push_back(outPath.filename().string());
    return result;
}

namespace {

// Файл считается новым, если .cml нет или он старше .aml.
bool needsConversion(std::filesystem::path const& amlPath) {
    std::error_code ec;
    auto outPath = outputDir() / (amlPath.stem().string() + ".cml");
    if (!std::filesystem::exists(outPath, ec)) return true;
    auto amlTime = std::filesystem::last_write_time(amlPath, ec);
    if (ec) return true;
    auto outTime = std::filesystem::last_write_time(outPath, ec);
    if (ec) return true;
    return outTime < amlTime;
}

std::optional<AutoloadNotice> g_pendingNotice;

} // namespace

AutoConvertResult autoConvertNewFiles() {
    AutoConvertResult result;
    ensureDirs();
    if (!Mod::get()->getSettingValue<bool>("auto-convert")) return result;

    for (auto const& path : scanAmlFiles()) {
        if (!needsConversion(path)) continue;
        try {
            ConvertResult r = convertAmlFile(path);
            result.converted++;
            result.convertedNames.push_back(path.filename().string());
            log::info("AML to CML: converted {} ({} TPS, {} clicks)",
                      path.filename().string(), formatTps(r.tps), r.clicks);
        } catch (std::exception& e) {
            result.failed++;
            log::warn("AML to CML: cannot convert {}: {}", path.filename().string(), e.what());
        }
    }

    if (result.converted > 0 || result.failed > 0) {
        std::string text = "AML to CML: converted " + std::to_string(result.converted) + " macro(s)";
        if (!result.convertedNames.empty()) {
            text += ": ";
            size_t shown = std::min<size_t>(result.convertedNames.size(), 3);
            for (size_t i = 0; i < shown; i++) {
                if (i) text += ", ";
                text += result.convertedNames[i];
            }
            if (result.convertedNames.size() > shown) {
                text += " and " + std::to_string(result.convertedNames.size() - shown) + " more";
            }
        }
        if (result.failed > 0) {
            text += "; " + std::to_string(result.failed) + " failed (see log)";
        }
        g_pendingNotice = AutoloadNotice{text, result.failed > 0};
    }
    return result;
}

std::optional<AutoloadNotice> takeAutoloadNotice() {
    auto notice = g_pendingNotice;
    g_pendingNotice.reset();
    return notice;
}

ConverterPopup* ConverterPopup::create() {
    auto* ret = new ConverterPopup();
    if (ret->init()) {
        ret->autorelease();
        return ret;
    }
    delete ret;
    return nullptr;
}

bool ConverterPopup::init() {
    if (!Popup::init(kPopupWidth, kPopupHeight, "GJ_square01.png")) return false;
    this->setID("converter-popup"_spr);
    this->setTitle("AML to CML");

    addLabel(m_mainLayer, "hint-label"_spr,
             "Drop .aml files into this folder (auto-convert on start):",
             0.42f, {190, 196, 214}, {kCenterX, 196.f});

    std::string pathText = inputDir().string();
    float pathScale = pathText.size() > 58 ? 0.3f : 0.36f;
    addLabel(m_mainLayer, "input-path-label"_spr, pathText, pathScale,
             {255, 224, 130}, {kCenterX, 178.f});

    m_scroll = ScrollLayer::create({kListWidth, kListHeight});
    m_scroll->setID("file-scroll"_spr);
    m_scroll->setPosition({kCenterX, 58.f + kListHeight / 2.f});
    m_mainLayer->addChild(m_scroll, 2);

    auto* bottomMenu = CCMenu::create();
    bottomMenu->setID("bottom-menu"_spr);
    bottomMenu->setPosition({0.f, 0.f});
    m_mainLayer->addChild(bottomMenu, 3);

    auto* refreshSpr = ButtonSprite::create("Refresh");
    refreshSpr->setScale(0.55f);
    auto* refreshBtn = CCMenuItemExt::createSpriteExtra(refreshSpr, [this](CCMenuItemSpriteExtra*) {
        this->rebuildList();
    });
    refreshBtn->setID("refresh-button"_spr);
    refreshBtn->setPosition({kCenterX - 70.f, 30.f});
    bottomMenu->addChild(refreshBtn);

    auto* allSpr = ButtonSprite::create("Convert All");
    allSpr->setScale(0.55f);
    auto* allBtn = CCMenuItemExt::createSpriteExtra(allSpr, [this](CCMenuItemSpriteExtra*) {
        this->convertAll();
    });
    allBtn->setID("convert-all-button"_spr);
    allBtn->setPosition({kCenterX + 70.f, 30.f});
    bottomMenu->addChild(allBtn);

    this->rebuildList();
    return true;
}

void ConverterPopup::rebuildList() {
    ensureDirs();
    m_files = scanAmlFiles();

    auto* content = m_scroll->m_contentLayer;
    content->removeAllChildren();

    if (m_files.empty()) {
        addLabel(content, "empty-label"_spr, "No .aml files found", 0.5f,
                 {190, 196, 214}, {kListWidth / 2.f, kListHeight / 2.f});
        m_scroll->scrollToTop();
        return;
    }

    float total = static_cast<float>(m_files.size()) * kRowHeight +
                  (m_files.size() > 1 ? static_cast<float>(m_files.size() - 1) * kRowGap : 0.f);
    float contentHeight = std::max(kListHeight, total);
    content->setContentSize({kListWidth, contentHeight});

    auto* rowMenu = CCMenu::create();
    rowMenu->setID("row-menu"_spr);
    rowMenu->setPosition({0.f, 0.f});
    rowMenu->setContentSize({kListWidth, contentHeight});

    for (size_t i = 0; i < m_files.size(); i++) {
        float rowBottom = contentHeight - static_cast<float>(i) * (kRowHeight + kRowGap) - kRowHeight;
        float rowX = (kListWidth - kRowWidth) * 0.5f;

        auto* card = NineSlice::create("square02b_001.png");
        if (!card) continue;
        card->setID("file-row-" + std::to_string(i));
        card->setContentSize({kRowWidth, kRowHeight});
        card->setAnchorPoint({0.f, 0.f});
        card->setPosition({rowX, rowBottom});
        card->setColor({0, 0, 0});
        card->setOpacity(75);
        content->addChild(card);

        addLabel(card, "file-name"_spr, truncateName(m_files[i].filename().string()), 0.42f,
                 {240, 242, 250}, {10.f, kRowHeight / 2.f}, {0.f, 0.5f});

        auto* spr = ButtonSprite::create("Convert");
        spr->setScale(0.45f);
        auto* btn = CCMenuItemExt::createSpriteExtra(spr, [this, path = m_files[i]](CCMenuItemSpriteExtra*) {
            this->convertOne(path);
        });
        btn->setID("convert-button-" + std::to_string(i));
        btn->setPosition({rowX + kRowWidth - 52.f, rowBottom + kRowHeight / 2.f});
        rowMenu->addChild(btn);
    }

    content->addChild(rowMenu, 10);
    m_scroll->scrollToTop();
}

void ConverterPopup::convertOne(std::filesystem::path const& amlPath) {
    try {
        ConvertResult r = convertAmlFile(amlPath);
        std::string text = amlPath.filename().string() + "\n\n" +
            formatTps(r.tps) + " TPS, " + std::to_string(r.clicks) + " clicks, " +
            std::to_string(r.events) + " events";
        if (r.removed > 0) text += "\nRemoved orphan releases: " + std::to_string(r.removed);
        text += "\n\nSaved to:";
        for (auto const& name : r.writtenFiles) text += "\n" + name;
        showAlert("Converted", text);
    } catch (std::exception& e) {
        showAlert("Error", std::string(e.what()));
    }
}

void ConverterPopup::convertAll() {
    if (m_files.empty()) {
        showAlert("No files", "No .aml files found in:\n" + inputDir().string());
        return;
    }
    int ok = 0;
    int failed = 0;
    std::string firstError;
    for (auto const& path : m_files) {
        try {
            convertAmlFile(path);
            ok++;
        } catch (std::exception& e) {
            failed++;
            if (firstError.empty()) firstError = path.filename().string() + ": " + e.what();
        }
    }
    std::string text = "Converted: " + std::to_string(ok);
    if (failed > 0) text += "\nFailed: " + std::to_string(failed) + "\n\nFirst error:\n" + firstError;
    showAlert("Batch conversion", text);
}

} // namespace aml2cml
