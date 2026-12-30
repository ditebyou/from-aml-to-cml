#include <Geode/Geode.hpp>
#include <Geode/modify/MenuLayer.hpp>

#include "ui/ConverterPopup.hpp"

using namespace geode::prelude;

$on_mod(Loaded) {
    aml2cml::ensureDirs();
    log::info("AML to CML loaded. Drop .aml files into: {}", aml2cml::inputDir().string());
}

class $modify(AmlMenuLayer, MenuLayer) {
    void onEnter() {
        MenuLayer::onEnter();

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
