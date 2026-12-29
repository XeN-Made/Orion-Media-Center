// ORION Media Center - Tests: the library in the language chosen, and in another after it.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "console_scenes.hpp"

#include "core/i18n.hpp"
#include "orion/console_share.hpp"
#include "orion/romm.hpp"
#include "orion/shares.hpp"
#include "orion/steamgriddb.hpp"
#include "orion/updates.hpp"
#include "ui/components/component.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace
{

using hui::Action;
using hui::Direction;
using hui::audio::Cue;
using hui::i18n::Language;
using hui::i18n::plural;
using hui::i18n::tr;
using hui::i18n::trf;
using hui::testing::StandInConsole;

// All that ORION says, as one language says it: tells whether a text on
// screen is a sentence of that language's.
class Sentences
{
  public:
    // english: a language ORION ships, which has every sentence by its
    // English; language: nullptr is English itself.
    Sentences(const Language &english, const Language *language)
    {
        for (const auto &one : english.strings)
        {
            const std::string *said = &one.first;
            if (language != nullptr)
            {
                const auto own = language->strings.find(one.first);
                if (own != language->strings.end())
                    said = &own->second;
            }
            said_.push_back(plain(*said));
        }
    }
    // The whole of a sentence, whatever stands at its {0}, or a line of one
    // that was broken into several.
    bool has(const std::string &text) const
    {
        const std::string sought = plain(text);
        return std::any_of(said_.begin(), said_.end(), [&](const std::string &one)
                           { return fits(sought, one) || is_line_of(sought, one); });
    }

  private:
    static constexpr std::size_t kHole = 3;       // "{0}"
    static constexpr std::size_t kTellingOf = 14; // a line this long is no other sentence's

    static std::string plain(std::string text)
    {
        std::replace(text.begin(), text.end(), '\n', ' ');
        return hui::ui::upper(text); // some looks write in capitals
    }
    static std::size_t hole(std::string_view text)
    {
        for (std::size_t i = 0; i + 2 < text.size(); ++i)
        {
            if (text[i] == '{' && text[i + 2] == '}')
                return i;
        }
        return std::string_view::npos;
    }
    static bool fits(std::string_view text, std::string_view sentence)
    {
        if (hole(sentence) != std::string_view::npos && !tells(sentence))
            return false;
        std::size_t at = 0; // how much of the text has been read
        for (bool first = true;; first = false)
        {
            const std::size_t end = hole(sentence);
            const std::string_view piece = sentence.substr(0, end);
            if (end == std::string_view::npos)
                return first ? text == piece
                             : text.size() - at >= piece.size() && text.ends_with(piece);
            const std::size_t found = text.find(piece, at);
            if (found == std::string_view::npos || (first && found != 0))
                return false;
            at = found + piece.size();
            sentence.remove_prefix(end + kHole);
        }
    }
    // "{0} of {1}" is little more than what it is filled with.
    static bool tells(std::string_view sentence)
    {
        return std::count_if(sentence.begin(), sentence.end(),
                             [](char c)
                             {
                                 const auto letter = static_cast<unsigned char>(c);
                                 return letter >= 0x80 || std::isalpha(letter) != 0;
                             }) >= 5;
    }
    static bool is_line_of(std::string_view text, std::string_view sentence)
    {
        return text.size() >= kTellingOf && text.find(' ') != std::string_view::npos &&
               sentence.find(text) != std::string_view::npos;
    }

    std::vector<std::string> said_;
};

// A console with a network: GitHub (this ORION is the newest, and no themes
// are shared), a RomM with two games and a NAS with two more.
class LibraryLanguages : public hui::testing::ConsoleScenes
{
  protected:
    using Design = hui::app::Concept;
    static constexpr const char *kVersion = "01.300.000";
    static constexpr const char *kRomm = "http://192.0.2.10:8080";

    void SetUp() override
    {
        ConsoleScenes::SetUp();
        // ORION's languages are beside its themes.
        library_.themes_dir = std::string(HUI_SOURCE_DIR) + "/assets/themes";
        context_.version = kVersion;
        write(dir_ + "/play-log.txt", "1000 1060 PPSA90102\n2000 5060 PPSA90103\n");
    }
    void TearDown() override
    {
        hui::i18n::use(nullptr);
        ConsoleScenes::TearDown();
    }

    void connect()
    {
        console_.set_web(
            [](const StandInConsole::Request &asked)
            {
                const auto is = [&](const std::string &address)
                { return asked.url.rfind(address, 0) == 0; };
                const std::string romm = kRomm;
                StandInConsole::Answer answer;
                if (asked.url == hui::orion::kLatestRelease)
                    answer.body = std::string("{\"tag_name\": \"") + kVersion +
                                  "\", \"html_url\": \"https://github.invalid/release\"}";
                else if (is(romm + "/api/platforms"))
                    answer.body = "[{\"id\": 1, \"slug\": \"gba\", \"fs_slug\": \"gba\", "
                                  "\"name\": \"gba\", \"rom_count\": 2}]";
                else if (is(romm + "/api/roms?"))
                    answer.body = "{\"items\": [" + rom(7, "Moss Engine") + ", " +
                                  rom(8, "Quiet Orbit") + "], \"total\": 2}";
                else if (is(romm + "/api/saves") || is(romm + "/api/states"))
                    answer.body = "[]";
                answer.ok = !answer.body.empty();
                if (!answer.ok)
                    answer.error = "HTTP 404";
                return answer;
            });
        ASSERT_TRUE(hui::orion::write_service_key(dir_, hui::orion::kRommUrl, kRomm).empty());
        ASSERT_TRUE(hui::orion::write_service_key(dir_, hui::orion::kRommToken, "tok").empty());

        const std::string nas = dir_ + "/nas";
        write(nas + "/gba/Rune Song.gba", "a game");
        write(nas + "/snes/Paper Moth.sfc", "another");
        console_.add_drive("192.0.2.20", "games", nas, "kit", "pw");
        std::vector<hui::orion::Share> shares;
        hui::orion::Share share;
        share.server = "192.0.2.20";
        share.share = "games";
        share.user = "kit";
        const std::string id = hui::orion::add_share(shares, share).id;
        ASSERT_TRUE(hui::orion::save_shares(dir_, shares));
        ASSERT_TRUE(
            hui::orion::write_service_key(dir_, hui::orion::share_password_key(id), "pw").empty());
        // A game listed from the drive, which has it no more.
        install_retroarch();
        library_.emulator.apps.back().games = 5;
        hui::library::Title &amber = game("Amber Vault");
        amber.remote = "smb://" + id + "/gba/Amber Vault.bin";
        std::filesystem::remove(amber.path);
    }
    static std::string rom(int id, const std::string &name)
    {
        return "{\"id\": " + std::to_string(id) +
               ", \"platform_id\": 1, \"platform_fs_slug\": \"gba\", \"name\": \"" + name +
               "\", \"fs_name\": \"" + name + ".gba\", \"fs_size_bytes\": 4}";
    }

    // The row under or over the one that explains itself like this: a row
    // that says how something went is found by the one beside it. (Its
    // beginning is looked for: the whole may take more than a line.)
    void to_row_beside(Design &design, std::string_view description, Direction way)
    {
        to_setting(design, hui::ui::first_letters(tr(description), 40));
        send(design, nav(way));
        send(design, idle(), kUnfold);
    }

    // What every text on screen is checked against, once each.
    void expect_not_said(const Design &design, const std::string &place, const Sentences &before,
                         const Sentences &now)
    {
        for (const std::string &text : said(design))
        {
            if (seen_.insert(text).second && before.has(text) && !now.has(text))
                ADD_FAILURE() << place << ": \"" << text << "\" is in the language before";
        }
    }
    // The library, Activity, then every row of every section of Settings.
    template <typename Look> void walk(Design &design, Look look)
    {
        while (in_settings(design))
            send(design, press(Action::back));
        send(design, idle(), 1.0f);
        look("the library");
        send(design, press(Action::l3));
        send(design, idle(), 0.5f);
        look("Activity");
        send(design, press(Action::back));
        send(design, press(Action::r3));
        look("the sections");
        send(design, nav(Direction::right), 0.0f);
        for (int section = 0; section < 16; ++section)
        {
            for (int row = 0; row < 80; ++row)
            {
                send(design, idle(), 0.3f); // the row unfolds
                look("section " + std::to_string(section));
                send(design, nav(Direction::down), 0.0f);
                if (!played(Cue::focus))
                    break;
            }
            send(design, press(Action::page_next), 0.0f);
            if (played(Cue::error))
                break; // that was the last one
        }
    }

    std::set<std::string> seen_;
};

TEST_F(LibraryLanguages, TheHeadingOfTheRowIsInTheOneChosen)
{
    std::set<std::string> headings;
    for (const char *language : {"en", "de", "es", "hu", "pt-BR", "sv", "ja", "zh-Hans"})
    {
        hui::orion::LibraryPrefs prefs;
        prefs.language = language;
        auto design = show(prefs);
        send(*design, idle(), 1.0f);
        const std::string heading = tr("Continue playing");
        EXPECT_TRUE(says(*design, heading)) << language << ": " << screen(*design);
        headings.insert(heading);
        // Another one is chosen: it goes along.
        speak(*design, std::string(language) == "de" ? "es" : "de");
        send(*design, press(Action::back));
        send(*design, press(Action::back));
        send(*design, idle(), 1.0f);
        EXPECT_NE(tr("Continue playing"), heading);
        EXPECT_TRUE(says(*design, tr("Continue playing"))) << language << ": " << screen(*design);
        EXPECT_FALSE(says(*design, heading)) << language << ": " << screen(*design);
    }
    EXPECT_EQ(headings.size(), 8u);
}

// So is the full screen view: its tabs, what its buttons and its icons say,
// and its clock.
TEST_F(LibraryLanguages, TheFullScreenViewIsInTheOneChosen)
{
    console_.set_clock(hui::DayClock{20, 7, true});
    hui::orion::LibraryPrefs prefs;
    prefs.full_screen = true;
    prefs.full_screen_layout = "row";
    prefs.language = "hu";
    auto design = show(prefs);
    const auto in_it = [&](const std::vector<std::string> &words)
    {
        send(*design, idle(), 1.2f);
        for (const std::string &word : words)
            EXPECT_TRUE(says(*design, word)) << word << ": " << screen(*design);
    };
    // The first is a homebrew program: it is opened, not played.
    in_it({"Kedvencek", "Megnyitás", "du. 8:07"});
    speak(*design, "de");
    send(*design, press(Action::back));
    send(*design, press(Action::back));
    in_it({"Favoriten", "Öffnen", "8:07 PM"});
    send(*design, nav(Direction::down));
    send(*design, nav(Direction::right));
    in_it({"Mehr"});
    // What is searched for is quoted as the language quotes, in the view and
    // in the library.
    send(*design, press(Action::north));
    type(*design, "glyph");
    done(*design);
    in_it({"„glyph“", "Glyph Garden"});
    send(*design, press(Action::touch));
    in_it({"„glyph“", "Glyph Garden"});
}

// The page a phone opens from a QR code is in it as well, and in the next
// one as soon as that is chosen.
TEST_F(LibraryLanguages, ThePageForAPhoneIsInTheOneChosen)
{
    hui::orion::LibraryPrefs prefs;
    prefs.language = "de";
    auto design = show(prefs);
    const auto on_page = [&](const std::string &text)
    { return page().find("<button>" + text + "</button>") != std::string::npos; };
    EXPECT_TRUE(on_page("Speichern"));
    speak(*design, "es");
    EXPECT_TRUE(on_page("Guardar"));
    speak(*design, "en");
    EXPECT_TRUE(on_page("Save"));
}

// What the console says once ORION has closed is the launch helper's, which
// knows only English: it is told the words with what it is asked to do.
TEST_F(LibraryLanguages, TheLaunchHelperIsToldItsWords)
{
    const auto asked = [&](const std::string &language, const std::vector<std::string> &has)
    {
        const std::vector<std::string> request = lines(read("launch-request.txt"));
        for (const std::string &line : has)
            EXPECT_NE(std::find(request.begin(), request.end(), line), request.end())
                << language << " lacks " << line << "\n"
                << read("launch-request.txt");
        EXPECT_EQ(std::any_of(request.begin(), request.end(),
                              [](const std::string &line) { return line.rfind("@say ", 0) == 0; }),
                  language != "en");
    };
    hui::orion::LibraryPrefs prefs;
    prefs.launch_animation = false;
    for (const char *language : {"de", "en"})
    {
        const bool german = std::string(language) == "de";
        prefs.language = language;
        {
            auto design = show(prefs);
            send(*design, press(Action::confirm));
            asked(language,
                  german ? std::vector<std::string>{"@notify Schließe Ciel Ouvert über das "
                                                    "PS-Tasten-Menü, um zu ORION zurückzukehren",
                                                    "@say The system did not start {0} ({1})\t"
                                                    "Das System hat {0} nicht gestartet ({1})"}
                         : std::vector<std::string>{"@notify Close Ciel Ouvert from the PS button "
                                                    "menu to return to ORION"});
        }
        auto design = show(prefs);
        send(*design, idle(), 0.1f);
        choose(*design, tr("Remove…"));
        pick(*design, tr("Remove from home screen…"));
        send(*design, nav(Direction::right));
        send(*design, press(Action::confirm));
        asked(language, german ? std::vector<std::string>{"@remove home\tPPSA90108\tCiel Ouvert",
                                                          "@say {0} left the home screen\t{0} ist "
                                                          "nicht mehr auf dem Startbildschirm"}
                               : std::vector<std::string>{"@remove home\tPPSA90108\tCiel Ouvert"});
    }
}

// Opened in a language, nothing of ORION's is said in English that the
// language has words for. What a row says before there is anything to tell
// ("Not checked yet") was.
TEST_F(LibraryLanguages, NothingIsInEnglishThatHasWordsInIt)
{
    for (const char *language : {"de", "es", "hu", "pt-BR", "sv", "ja", "zh-Hans"})
    {
        hui::orion::LibraryPrefs prefs;
        prefs.language = language;
        prefs.auto_art = false;
        prefs.check_updates = false;
        auto design = show(prefs);
        const Language *now = hui::i18n::current();
        ASSERT_NE(now, nullptr);
        const Sentences english(*now, nullptr);
        const Sentences own(*now, now);
        seen_.clear();
        walk(*design, [&](const std::string &place)
             { expect_not_said(*design, language + (", " + place), english, own); });
        for (const char *line :
             {"Not checked yet", "Covers from the internet for games without one"})
        {
            EXPECT_TRUE(now->strings.contains(line)) << language << ": " << line;
            to_setting(*design, hui::ui::first_letters(tr(line), 40));
        }
    }
}

// What stays on screen until there is something newer to say was put into
// words once, and was still read in the language before when another was
// chosen: what a scan found, what the network drives and RomM have, the last
// look for box art and for an update, why the drives are not shared, how full
// the console is, and all that ended since ORION opened.
TEST_F(LibraryLanguages, NothingStaysInTheOneBefore)
{
    connect();
    write(dir_ + "/drives-space.txt", "/data\t800000000000\t500000000000\n");
    hui::orion::ConsoleShare shared;
    shared.on = true;
    shared.password = "pw";
    ASSERT_TRUE(hui::orion::write_console_share(dir_, shared));
    write(dir_ + "/smb-share-status.txt", "busy\n");
    hui::orion::LibraryPrefs prefs;
    prefs.auto_art = false; // looked for when it is asked for
    auto design = show(prefs);
    started(*design);

    to_emulators(*design);
    listen();
    send(*design, press(Action::confirm));
    ASSERT_TRUE(hears(*design, Cue::error)) << screen(*design);
    EXPECT_TRUE(shows(*design, "Could not copy Amber Vault: ")) << screen(*design);

    press_setting(*design, "Finds the emulators on this");
    context_.rescan_requested = false;
    ++library_.generation;
    ASSERT_TRUE(wait_for(*design, "Found 1 emulator, 5 games")) << screen(*design);
    press_setting(*design, "Covers from the internet");
    ASSERT_TRUE(wait_for(*design, "Last run: Found 0 of ")) << screen(*design);
    to_row_beside(*design, "Each time ORION opens, it asks GitHub whether a newer ORION is out",
                  Direction::up);
    ASSERT_TRUE(wait_for(*design, "ORION 01.300.000 is the newest")) << screen(*design);
    to_row_beside(*design,
                  "The PCs and NAS drives sharing folders here, then the folders they share",
                  Direction::down);
    send(*design, press(Action::confirm));
    ASSERT_TRUE(wait_for(*design, "2 files found")) << screen(*design);
    const char *const over_the_list = "A game already on the console (the same file, or the same "
                                      "name on the same system) shows once, from the console";
    to_row_beside(*design, over_the_list, Direction::down);
    send(*design, press(Action::confirm));
    ASSERT_TRUE(wait_for(*design, "Last sync: 2 games on 1 system")) << screen(*design);
    context_.rescan_requested = false; // the library has been read again since

    // From English to one after another, and back.
    const Language *before = hui::i18n::current();
    ASSERT_EQ(before, nullptr);
    std::unique_ptr<Language> every;
    for (const char *language : {"de", "hu", "pt-BR", ""})
    {
        speak(*design, language);
        const Language *now = hui::i18n::current();
        if (!every)
            every = std::make_unique<Language>(*now);

        to_setting(*design, trf("Found {0}, {1}", {plural(1, "{0} emulator", "{0} emulators"),
                                                   plural(5, "{0} game", "{0} games")}));
        to_setting(*design, trf("ORION {0} is the newest", {kVersion}));
        to_setting(*design, plural(2, "{0} file found", "{0} files found"));
        to_setting(*design,
                   tr("Another app already shares this console's drives (port 445 is taken)"));
        to_row_beside(*design, over_the_list, Direction::down);
        EXPECT_TRUE(mentions(*design, plural(2, "{0} game", "{0} games"))) << screen(*design);

        const Sentences were(*every, before);
        const Sentences are(*every, now);
        ASSERT_TRUE(were.has(before == nullptr ? "Continue playing"
                                               : before->strings.at("Continue playing")));
        seen_.clear();
        std::set<std::string> places;
        walk(*design,
             [&](const std::string &place)
             {
                 expect_not_said(*design, place, were, are);
                 if (place == "the library")
                     EXPECT_TRUE(says(*design, tr("The console's storage") + ": " +
                                                   trf("{0} free of {1}", {"500 GB", "800 GB"})))
                         << screen(*design);
                 places.insert(place);
             });
        EXPECT_GT(places.size(), 10u);
        before = now;
    }
}

// The setup's first question is the language; its scan has said what it
// found by the time the player goes back to it.
TEST_F(LibraryLanguages, TheSetupSaysWhatItFoundAgain)
{
    library_.offer_setup = true;
    hui::orion::LibraryPrefs prefs;
    prefs.setup_done = false;
    prefs.auto_art = false;
    auto design = show(prefs);
    send(*design, idle(), 1.0f);
    int steps = 0;
    const auto to_scan = [&]()
    {
        for (int row = 0; row < 20 && !says(*design, tr("Scan for emulators")); ++row)
        {
            send(*design, press(Action::page_next));
            ++steps;
        }
        ASSERT_TRUE(says(*design, tr("Scan for emulators"))) << screen(*design);
    };
    to_scan();
    for (int row = 0; row < 20 && !shows(*design, "Finds the emulators on this"); ++row)
        send(*design, nav(Direction::down), kUnfold);
    send(*design, press(Action::confirm));
    ASSERT_TRUE(context_.rescan_requested);
    context_.rescan_requested = false;
    ++library_.generation;
    ASSERT_TRUE(wait_for(*design, "Found 0 emulators, 0 games")) << screen(*design);

    while (steps-- > 0)
        send(*design, press(Action::page_prev));
    for (int row = 0; row < 20 && !shows(*design, "Automatic follows the console's language");
         ++row)
        send(*design, nav(Direction::up), kUnfold);
    for (int choice = 0; choice < 12 && saved().language != "de"; ++choice)
        send(*design, nav(Direction::right), 0.0f);
    ASSERT_EQ(saved().language, "de");
    steps = 0;
    to_scan();
    const std::string found = trf("Found {0}, {1}", {plural(0, "{0} emulator", "{0} emulators"),
                                                     plural(0, "{0} game", "{0} games")});
    EXPECT_NE(found, "Found 0 emulators, 0 games");
    for (int row = 0; row < 20 && !shows(*design, found); ++row)
        send(*design, nav(Direction::down), kUnfold);
    EXPECT_TRUE(shows(*design, found)) << screen(*design);
}

} // namespace
