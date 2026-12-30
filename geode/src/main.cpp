#include <Geode/Geode.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/ui/Notification.hpp>

#include "ui/ConverterPopup.hpp"

using namespace geode::prelude;

$on_mod(Loaded) {
    aml2cml::ensureDirs();
    auto result = aml2cml::autoConvertNewFiles();
    if (result.converted > 0 || result.failed > 0) {
        log::info("AML to CML: auto-convert on start — converted {}, failed {}",
                  result.converted, result.failed);
    } else {
        log::info("AML to CML loaded. Drop .aml files into: {}", aml2cml::inputDir().string());
    }
}

class $modify(AmlMenuLayer, MenuLayer) {
    void onEnter() {
        MenuLayer::onEnter();

        if (auto notice = aml2cml::takeAutoloadNotice()) {
            geode::Notification::create(
                notice->text,
                notice->hasFailure ? geode::NotificationIcon::Warning : geode::NotificationIcon::Success,
                geode::NOTIFICATION_LONG_TIME)
                ->show();
        }

        if (this->getChildByID("aml2cml-menu"_spr)) return;

        auto* menu = CCMenu::create();
        menu->setID("aml2cml-menu"_spr);
        menu->setPosition({86.f, 34.f});

        auto* spr = ButtonSprite::create("AML to CML");
        spr->setScale(0.5f);
        auto* button = CCMenuItemExt::createSpriteExtra(spr, [this](CCMenuItemSpriteExtra*) {
            if (auto* popup = aml2cml::ConverterPopup::create()) {
                popup->show();
            }
        });
        button->setID("aml2cml-button"_spr);
        menu->addChild(button);
        this->addChild(menu, 20);
    }
};
