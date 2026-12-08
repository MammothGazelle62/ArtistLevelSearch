#pragma once

#include <Geode/Geode.hpp>
#include <Geode/ui/TextInput.hpp>
#include <Geode/ui/ScrollLayer.hpp>
#include <Geode/utils/web.hpp>

#include <set>
#include <vector>

using namespace geode::prelude;

struct SongEntry {
    int id = 0;
    std::string title;
};

// Popup: nhập tên tác giả -> lấy bài hát của tác giả -> gom TẤT CẢ level dùng
// các bài đó vào một danh sách duy nhất (sắp xếp theo lượt thích).
class ArtistSearchPopup : public Popup, public LevelManagerDelegate {
protected:
    TextInput* m_input = nullptr;
    CCLabelBMFont* m_status = nullptr;
    ScrollLayer* m_scroll = nullptr;
    async::TaskHolder<web::WebResponse> m_listener;

    // Trạng thái thu thập level
    std::vector<SongEntry> m_songs;
    std::vector<Ref<GJGameLevel>> m_levels;
    std::set<int> m_seenLevels;
    size_t m_songIdx = 0;
    int m_page = 0;
    int m_total = 0;
    int m_maxPages = 2;
    bool m_collecting = false;

    bool init();
    ~ArtistSearchPopup() override;

    void onSearch(CCObject*);
    void onOpenLevel(CCObject*);

    void setStatus(std::string const& text);
    void startCollecting(std::vector<SongEntry> songs);
    void requestCurrentPage();
    void advance();
    void finish();
    void showLevels();

    // LevelManagerDelegate
    void loadLevelsFinished(CCArray* levels, char const* key, int type) override;
    void loadLevelsFailed(char const* key, int type) override;
    void setupPageInfo(std::string info, char const* key) override;

    void handleLevels(CCArray* levels);

public:
    static ArtistSearchPopup* create();
};
