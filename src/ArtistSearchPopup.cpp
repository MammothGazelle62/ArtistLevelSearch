#include "ArtistSearchPopup.hpp"

#include <algorithm>
#include <regex>
#include <set>

#include <Geode/binding/GameLevelManager.hpp>
#include <Geode/binding/GJGameLevel.hpp>
#include <Geode/binding/GJSearchObject.hpp>
#include <Geode/binding/LevelInfoLayer.hpp>

namespace {
    // Một số field của GJGameLevel là int, một số là kiểu bọc (có .value()).
    template <class T>
    int asInt(T const& v) {
        if constexpr (requires { v.value(); }) return static_cast<int>(v.value());
        else return static_cast<int>(v);
    }

    // Tên tác giả -> subdomain Newgrounds (chữ thường, '_' và khoảng trắng -> '-')
    std::string toNgSlug(std::string const& name) {
        std::string out;
        for (unsigned char c : name) {
            if (std::isalnum(c)) out.push_back(static_cast<char>(std::tolower(c)));
            else if (c == ' ' || c == '_' || c == '-') out.push_back('-');
        }
        while (!out.empty() && out.front() == '-') out.erase(out.begin());
        while (!out.empty() && out.back() == '-') out.pop_back();
        return out;
    }

    std::string decodeHtml(std::string s) {
        static const std::pair<const char*, const char*> table[] = {
            {"&amp;", "&"}, {"&quot;", "\""}, {"&#039;", "'"},
            {"&#39;", "'"}, {"&lt;", "<"}, {"&gt;", ">"},
        };
        for (auto const& [from, to] : table) {
            size_t pos = 0;
            std::string f = from;
            while ((pos = s.find(f, pos)) != std::string::npos) {
                s.replace(pos, f.size(), to);
                pos += std::string(to).size();
            }
        }
        return s;
    }

    // Lấy (id, tên) bài hát từ HTML trang /audio của nghệ sĩ trên Newgrounds.
    std::vector<SongEntry> parseSongs(std::string const& html) {
        std::vector<SongEntry> songs;
        std::set<int> seen;

        std::regex withTitle(
            R"re(audio/listen/(\d+)"[^>]*?title="([^"]*)")re",
            std::regex::icase
        );
        for (std::sregex_iterator it(html.begin(), html.end(), withTitle), end; it != end; ++it) {
            int id = std::atoi((*it)[1].str().c_str());
            if (id > 0 && seen.insert(id).second) {
                songs.push_back({id, decodeHtml((*it)[2].str())});
            }
        }

        std::regex idOnly(R"(audio/listen/(\d+))", std::regex::icase);
        for (std::sregex_iterator it(html.begin(), html.end(), idOnly), end; it != end; ++it) {
            int id = std::atoi((*it)[1].str().c_str());
            if (id > 0 && seen.insert(id).second) {
                songs.push_back({id, fmt::format("Song {}", id)});
            }
        }
        return songs;
    }
}

ArtistSearchPopup* ArtistSearchPopup::create() {
    auto ret = new ArtistSearchPopup();
    if (ret->init()) {
        ret->autorelease();
        return ret;
    }
    delete ret;
    return nullptr;
}

ArtistSearchPopup::~ArtistSearchPopup() {
    // Không để GameLevelManager giữ con trỏ tới popup đã bị huỷ
    auto glm = GameLevelManager::get();
    if (glm->m_levelManagerDelegate == static_cast<LevelManagerDelegate*>(this)) {
        glm->m_levelManagerDelegate = nullptr;
    }
}

bool ArtistSearchPopup::init() {
    if (!Popup::init(400.f, 280.f)) return false;

    this->setTitle("Tim level theo tac gia nhac");

    m_input = TextInput::create(250.f, "Ten tac gia (vd: Waterflame)", "bigFont.fnt");
    m_input->setMaxCharCount(40);
    m_mainLayer->addChildAtPosition(m_input, Anchor::Top, ccp(-50.f, -50.f));

    auto searchSpr = ButtonSprite::create("Tim", "goldFont.fnt", "GJ_button_01.png", 0.8f);
    auto searchBtn = CCMenuItemSpriteExtra::create(searchSpr, this, menu_selector(ArtistSearchPopup::onSearch));
    m_buttonMenu->addChildAtPosition(searchBtn, Anchor::Top, ccp(145.f, -50.f));

    m_status = CCLabelBMFont::create("Nhap ten tac gia (ten tai khoan Newgrounds)", "chatFont.fnt");
    m_status->setScale(0.7f);
    m_mainLayer->addChildAtPosition(m_status, Anchor::Top, ccp(0.f, -80.f));

    m_scroll = ScrollLayer::create(CCSize(360.f, 155.f));
    m_scroll->ignoreAnchorPointForPosition(false);
    m_scroll->setAnchorPoint(ccp(0.5f, 0.f));
    m_mainLayer->addChildAtPosition(m_scroll, Anchor::Bottom, ccp(0.f, 15.f));

    return true;
}

void ArtistSearchPopup::setStatus(std::string const& text) {
    m_status->setString(text.c_str());
    m_status->limitLabelWidth(360.f, 0.7f, 0.2f);
}

// ---- Bước 1: lấy danh sách bài hát của tác giả từ Newgrounds ----

void ArtistSearchPopup::onSearch(CCObject*) {
    if (m_collecting) return;

    auto slug = toNgSlug(m_input->getString());
    if (slug.empty()) {
        this->setStatus("Ten tac gia khong hop le");
        return;
    }

    this->setStatus("Dang tim bai hat cua tac gia...");
    m_scroll->m_contentLayer->removeAllChildren();

    auto url = fmt::format("https://{}.newgrounds.com/audio", slug);
    auto req = web::WebRequest();
    req.userAgent("Geode ArtistLevelSearch");

    m_listener.spawn(req.get(url), [this](web::WebResponse res) {
        if (!res.ok()) {
            this->setStatus(fmt::format("Khong tim thay tac gia (HTTP {})", res.code()));
            return;
        }
        auto songs = parseSongs(res.string().unwrapOr(""));
        if (songs.empty()) {
            this->setStatus("Tac gia nay khong co bai hat nao");
            return;
        }
        this->startCollecting(std::move(songs));
    });
}

// ---- Bước 2: với từng bài hát, tải các level dùng bài đó và gộp lại ----

void ArtistSearchPopup::startCollecting(std::vector<SongEntry> songs) {
    m_songs = std::move(songs);
    m_levels.clear();
    m_seenLevels.clear();
    m_songIdx = 0;
    m_page = 0;
    m_total = 0;
    m_maxPages = static_cast<int>(Mod::get()->getSettingValue<int64_t>("pages-per-song"));
    m_collecting = true;

    GameLevelManager::get()->m_levelManagerDelegate = this;
    this->requestCurrentPage();
}

void ArtistSearchPopup::requestCurrentPage() {
    if (m_songIdx >= m_songs.size()) {
        this->finish();
        return;
    }

    this->setStatus(fmt::format(
        "Bai {}/{} - {} level da tim thay...", m_songIdx + 1, m_songs.size(), m_levels.size()
    ));

    auto search = GJSearchObject::create(SearchType::Search);
    search->m_songID = m_songs[m_songIdx].id;
    search->m_customSongFilter = true; // nhạc Newgrounds
    search->m_songFilter = true;
    search->m_page = m_page;

    auto glm = GameLevelManager::get();
    glm->m_levelManagerDelegate = this;

    // Dùng bản lưu cache nếu đã có (giống LevelBrowserLayer), nếu không thì hỏi server
    if (auto stored = glm->getStoredOnlineLevels(search->getKey())) {
        this->handleLevels(stored);
    } else {
        glm->getOnlineLevels(search);
    }
}

void ArtistSearchPopup::setupPageInfo(std::string info, char const*) {
    // info có dạng "tổng:vị_trí:số_lượng"
    auto s = std::string(info);
    m_total = std::atoi(s.c_str());
}

void ArtistSearchPopup::loadLevelsFinished(CCArray* levels, char const*, int) {
    if (!m_collecting) return;
    this->handleLevels(levels);
}

void ArtistSearchPopup::loadLevelsFailed(char const*, int) {
    if (!m_collecting) return;
    // Không có level nào (hoặc lỗi) -> sang bài kế tiếp
    this->advance();
}

void ArtistSearchPopup::handleLevels(CCArray* levels) {
    if (levels) {
        for (auto level : CCArrayExt<GJGameLevel*>(levels)) {
            int id = asInt(level->m_levelID);
            if (id > 0 && m_seenLevels.insert(id).second) {
                m_levels.push_back(level);
            }
        }
    }

    // Còn trang tiếp theo của cùng bài hát?
    bool morePages = (m_page + 1) < m_maxPages && (m_page + 1) * 10 < m_total;
    if (morePages) {
        m_page++;
        this->requestCurrentPage();
    } else {
        this->advance();
    }
}

void ArtistSearchPopup::advance() {
    m_songIdx++;
    m_page = 0;
    m_total = 0;
    this->requestCurrentPage();
}

void ArtistSearchPopup::finish() {
    m_collecting = false;
    auto glm = GameLevelManager::get();
    if (glm->m_levelManagerDelegate == static_cast<LevelManagerDelegate*>(this)) {
        glm->m_levelManagerDelegate = nullptr;
    }

    if (m_levels.empty()) {
        this->setStatus("Khong co level nao dung nhac cua tac gia nay");
        return;
    }

    std::stable_sort(m_levels.begin(), m_levels.end(), [](auto const& a, auto const& b) {
        return asInt(a->m_likes) > asInt(b->m_likes);
    });

    this->setStatus(fmt::format(
        "Tim thay {} level tu {} bai hat (xep theo luot thich)", m_levels.size(), m_songs.size()
    ));
    this->showLevels();
}

// ---- Bước 3: hiển thị danh sách level gộp ----

void ArtistSearchPopup::showLevels() {
    auto content = m_scroll->m_contentLayer;
    content->removeAllChildren();

    constexpr float rowH = 36.f;
    float total = std::max(m_scroll->getContentSize().height, rowH * m_levels.size());
    content->setContentSize(CCSize(360.f, total));

    float y = total;
    for (size_t i = 0; i < m_levels.size(); i++) {
        auto level = m_levels[i].data();
        auto row = CCNode::create();
        row->setContentSize(CCSize(360.f, rowH));
        row->setPosition(ccp(0.f, y - rowH));

        auto name = CCLabelBMFont::create(std::string(level->m_levelName).c_str(), "bigFont.fnt");
        name->limitLabelWidth(240.f, 0.5f, 0.15f);
        name->setAnchorPoint(ccp(0.f, 0.5f));
        name->setPosition(ccp(8.f, rowH - 11.f));
        row->addChild(name);

        auto info = CCLabelBMFont::create(
            fmt::format("by {}  |  {} likes  |  {} downloads  |  song {}",
                std::string(level->m_creatorName), asInt(level->m_likes),
                asInt(level->m_downloads), asInt(level->m_songID)).c_str(),
            "chatFont.fnt"
        );
        info->limitLabelWidth(250.f, 0.6f, 0.2f);
        info->setAnchorPoint(ccp(0.f, 0.5f));
        info->setPosition(ccp(8.f, 9.f));
        row->addChild(info);

        auto spr = ButtonSprite::create("Xem", "bigFont.fnt", "GJ_button_01.png", 0.6f);
        auto btn = CCMenuItemSpriteExtra::create(spr, this, menu_selector(ArtistSearchPopup::onOpenLevel));
        btn->setTag(static_cast<int>(i));
        auto menu = CCMenu::create();
        menu->setPosition(ccp(325.f, rowH / 2));
        menu->addChild(btn);
        row->addChild(menu);

        content->addChild(row);
        y -= rowH;
    }
    m_scroll->scrollToTop();
}

void ArtistSearchPopup::onOpenLevel(CCObject* sender) {
    size_t idx = static_cast<size_t>(sender->getTag());
    if (idx >= m_levels.size()) return;

    auto scene = LevelInfoLayer::scene(m_levels[idx].data(), false);
    CCDirector::get()->pushScene(CCTransitionFade::create(0.5f, scene));
}
