#include <Geode/Geode.hpp>
#include <Geode/modify/MenuLayer.hpp>

#include "ArtistSearchPopup.hpp"

using namespace geode::prelude;

class $modify(ArtistMenuLayer, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) return false;

        auto spr = CCSprite::createWithSpriteFrameName("GJ_searchBtn_001.png");
        spr->setScale(0.9f);
        auto btn = CCMenuItemSpriteExtra::create(
            spr, this, menu_selector(ArtistMenuLayer::onArtistSearch)
        );
        btn->setID("artist-search-button"_spr);

        if (auto menu = this->getChildByID("bottom-menu")) {
            menu->addChild(btn);
            menu->updateLayout();
        }
        return true;
    }

    void onArtistSearch(CCObject*) {
        ArtistSearchPopup::create()->show();
    }
};
