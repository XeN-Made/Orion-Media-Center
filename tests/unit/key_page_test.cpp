// ORION Media Center - Tests: the key page, without a socket.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/key_page.hpp"

#include "core/i18n.hpp"
#include "core/save_file.hpp"
#include "core/zip.hpp"
#include "orion/languages.hpp"
#include "orion/romm.hpp"
#include "orion/shares.hpp"
#include "orion/steamgriddb.hpp"

#include "free_port.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <arpa/inet.h>
#include <cstdio>
#include <filesystem>
#include <map>
#include <netinet/in.h>
#include <string>
#include <string_view>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#include <utility>
#include <vector>

namespace hui
{
namespace
{

TEST(KeyPage, ReadsFormFields)
{
    std::string value;
    ASSERT_TRUE(orion::form_value("a=1&steamgriddb=ab%2Bc+d%3D&b=2", "steamgriddb", &value));
    EXPECT_EQ(value, "ab+c d=");
    ASSERT_TRUE(orion::form_value("steamgriddb=", "steamgriddb", &value));
    EXPECT_EQ(value, "");
    EXPECT_FALSE(orion::form_value("other=1", "steamgriddb", &value));

    EXPECT_FALSE(orion::request_complete("GET / HTTP/1.1\r\nHost: x\r\n"));
    EXPECT_TRUE(orion::request_complete("GET / HTTP/1.1\r\nHost: x\r\n\r\n"));
    EXPECT_FALSE(orion::request_complete("POST /key HTTP/1.1\r\nContent-Length: 5\r\n\r\nab"));
    EXPECT_TRUE(orion::request_complete("POST /key HTTP/1.1\r\ncontent-length: 2\r\n\r\nab"));
    ASSERT_TRUE(orion::form_value("steamgriddb=%zz%4", "steamgriddb", &value));
    EXPECT_EQ(value, "%zz%4"); // a broken escape is kept as it is
}

// The form, a key saved through it (never shown back), and anything else
// turned away.
TEST(KeyPage, SavesTheKeyFromTheForm)
{
    const std::string dir = ::testing::TempDir() + "orion-key-page";
    ASSERT_TRUE(save::ensure_directory(dir));
    std::remove((dir + "/keys.txt").c_str());
    bool saved = true;

    // A browser's spare connection, closed with nothing sent: no answer.
    EXPECT_TRUE(orion::answer_key_request("", dir, &saved).empty());

    std::string page = orion::answer_key_request("GET / HTTP/1.1\r\nHost: x\r\n\r\n", dir, &saved);
    EXPECT_FALSE(saved);
    EXPECT_EQ(page.rfind("HTTP/1.1 200 OK", 0), 0u);
    EXPECT_NE(page.find("no key yet"), std::string::npos);
    EXPECT_NE(page.find("<form method=\"post\" action=\"/key\">"), std::string::npos);

    const std::string post = "POST /key HTTP/1.1\r\nContent-Type: "
                             "application/x-www-form-urlencoded\r\nContent-Length: 28\r\n\r\n"
                             "steamgriddb=0123456789abcdef";
    page = orion::answer_key_request(post, dir, &saved);
    EXPECT_TRUE(saved);
    EXPECT_EQ(orion::read_service_key(dir, orion::kSteamGridDb), "0123456789abcdef");
    EXPECT_NE(page.find("Saved"), std::string::npos);
    EXPECT_EQ(page.find("0123456789abcdef"), std::string::npos); // the key is not echoed
    EXPECT_NE(orion::answer_key_request("GET / HTTP/1.1\r\n\r\n", dir, &saved).find("a key is set"),
              std::string::npos);

    // An empty key removes it.
    orion::answer_key_request("POST /key HTTP/1.1\r\n\r\nsteamgriddb=", dir, &saved);
    EXPECT_TRUE(saved);
    EXPECT_TRUE(orion::read_service_key(dir, orion::kSteamGridDb).empty());

    EXPECT_EQ(orion::answer_key_request("GET /secret HTTP/1.1\r\n\r\n", dir, &saved)
                  .rfind("HTTP/1.1 404", 0),
              0u);
    EXPECT_EQ(orion::answer_key_request("DELETE /key HTTP/1.1\r\n\r\n", dir, &saved)
                  .rfind("HTTP/1.1 405", 0),
              0u);
    EXPECT_EQ(orion::answer_key_request("POST /key HTTP/1.1\r\n\r\nother=1", dir, &saved)
                  .rfind("HTTP/1.1 400", 0),
              0u);
    EXPECT_FALSE(saved);
}

// RomM from a phone: the address saved (made a base address), a code left
// for ORION to pair with, a new server forgetting the old token.
TEST(KeyPage, TakesRommsAddressAndPairingCode)
{
    const std::string dir = ::testing::TempDir() + "orion-key-page-romm";
    ASSERT_TRUE(save::ensure_directory(dir));
    std::remove((dir + "/keys.txt").c_str());
    bool saved = false;
    std::string page = orion::answer_key_request(
        "POST /romm HTTP/1.1\r\n\r\nromm_url=192.168.1.20%3A8080&romm_code=AB12CD", dir, &saved);
    EXPECT_TRUE(saved);
    EXPECT_NE(page.find("pairing now"), std::string::npos);
    EXPECT_EQ(orion::read_service_key(dir, orion::kRommUrl), "http://192.168.1.20:8080");
    EXPECT_EQ(orion::read_service_key(dir, orion::kRommPairCode), "AB12CD");
    EXPECT_NE(orion::answer_key_request("GET / HTTP/1.1\r\n\r\n", dir, &saved)
                  .find("http://192.168.1.20:8080, not paired yet."),
              std::string::npos);

    ASSERT_TRUE(orion::write_service_key(dir, orion::kRommToken, "rmm_token").empty());
    orion::answer_key_request("POST /romm HTTP/1.1\r\n\r\nromm_url=https%3A%2F%2Fgames.example.com",
                              dir, &saved);
    EXPECT_EQ(orion::read_service_key(dir, orion::kRommUrl), "https://games.example.com");
    EXPECT_EQ(orion::read_service_key(dir, orion::kRommToken), ""); // another server

    // A form's answer opens the form's own tab, not the first.
    EXPECT_NE(page.find("data-tab=\"romm\""), std::string::npos);
    page = orion::answer_key_request("POST /romm HTTP/1.1\r\n\r\nromm_url=not%20an%20address", dir,
                                     &saved);
    EXPECT_NE(page.find("not an address"), std::string::npos);
    EXPECT_NE(page.find("data-tab=\"romm\""), std::string::npos);
    EXPECT_EQ(orion::answer_key_request("POST /romm HTTP/1.1\r\n\r\nromm_url=", dir, &saved)
                  .rfind("HTTP/1.1 400", 0),
              0u);
}

int connect_to(int port)
{
    const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in address = {};
    address.sin_family = AF_INET;
    address.sin_port = htons(static_cast<std::uint16_t>(port));
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    timeval limit = {3, 0};
    ::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &limit, sizeof(limit));
    if (::connect(fd, reinterpret_cast<const sockaddr *>(&address), sizeof(address)) != 0)
    {
        ::close(fd);
        return -1;
    }
    return fd;
}

std::string read_all(int fd)
{
    std::string text;
    char buffer[4096];
    for (;;)
    {
        const ssize_t got = ::recv(fd, buffer, sizeof(buffer), 0);
        if (got <= 0)
            break;
        text.append(buffer, static_cast<std::size_t>(got));
    }
    return text;
}

// A form is taken from the page itself, not from another website open in
// the same browser, nor from a name made to point at the console.
TEST(KeyPage, TakesFormsOnlyFromItself)
{
    const auto post = [](const std::string &headers)
    { return "POST /key HTTP/1.1\r\n" + headers + "\r\nsteamgriddb=abc"; };
    EXPECT_TRUE(orion::form_from_this_page(post("")));
    EXPECT_TRUE(orion::form_from_this_page(
        post("Host: 192.168.1.50:8765\r\norigin: http://192.168.1.50:8765\r\n")));
    EXPECT_FALSE(orion::form_from_this_page(
        post("Host: 192.168.1.50:8765\r\nOrigin: https://elsewhere.example\r\n")));
    EXPECT_FALSE(orion::form_from_this_page(
        post("Host: 192.168.1.50:8765\r\nOrigin: http://192.168.1.60:8765\r\n")));
    EXPECT_FALSE(orion::form_from_this_page(
        post("Host: rebound.example:8765\r\nOrigin: http://rebound.example:8765\r\n")));
    EXPECT_FALSE(orion::form_from_this_page(post("Host: 192.168.1.50:8765\r\nOrigin: null\r\n")));

    const std::string dir = ::testing::TempDir() + "hui-key-origin";
    ASSERT_TRUE(save::ensure_directory(dir));
    orion::write_service_key(dir, orion::kSteamGridDb, "");
    bool saved = false;
    const std::string refused = orion::answer_key_request(
        post("Host: 192.168.1.50:8765\r\nOrigin: https://elsewhere.example\r\n"), dir, &saved);
    EXPECT_EQ(refused.rfind("HTTP/1.1 403", 0), 0u);
    EXPECT_FALSE(saved);
    EXPECT_TRUE(orion::read_service_key(dir, orion::kSteamGridDb).empty());
}

// POST /smb adds a network drive: its address read either way, its password
// kept in keys.txt and never on the page; a bad address adds nothing.
TEST(KeyPage, AddsANetworkDrive)
{
    const std::string dir = ::testing::TempDir() + "orion-key-page-smb";
    ASSERT_TRUE(save::ensure_directory(dir));
    std::remove((dir + "/shares.json").c_str());
    std::remove((dir + "/keys.txt").c_str());
    bool saved = true;
    bool shares = false;
    const std::string body = "smb_address=%5C%5Cnas%5Cgames%5Croms&smb_user=player&"
                             "smb_password=hunter2";
    const std::string post =
        "POST /smb HTTP/1.1\r\nContent-Length: " + std::to_string(body.size()) + "\r\n\r\n" + body;
    const std::string page = orion::answer_key_request(post, dir, &saved, &shares);
    EXPECT_FALSE(saved);
    EXPECT_TRUE(shares);
    EXPECT_NE(page.find("it is added"), std::string::npos);
    EXPECT_NE(page.find("data-tab=\"smb\""), std::string::npos); // the answer opens its tab
    EXPECT_EQ(page.find("hunter2"), std::string::npos);
    EXPECT_NE(page.find("\\\\nas\\games\\roms"), std::string::npos); // listed now
    const std::vector<orion::Share> added = orion::load_shares(dir);
    ASSERT_EQ(added.size(), 1u);
    EXPECT_EQ(added[0].server, "nas");
    EXPECT_EQ(added[0].folder, "roms");
    EXPECT_EQ(added[0].user, "player");
    EXPECT_EQ(orion::read_service_key(dir, orion::share_password_key(added[0].id)), "hunter2");

    const std::string bad = "smb_address=nas";
    orion::answer_key_request(
        "POST /smb HTTP/1.1\r\nContent-Length: " + std::to_string(bad.size()) + "\r\n\r\n" + bad,
        dir, &saved, &shares);
    EXPECT_FALSE(shares);
    EXPECT_EQ(orion::load_shares(dir).size(), 1u);
}

// With a check, a drive that does not open is not kept, and the page says
// why in plain words; one that opens is.
TEST(KeyPage, TriesANetworkDriveBeforeAddingIt)
{
    const std::string dir = ::testing::TempDir() + "orion-key-page-smb-check";
    ASSERT_TRUE(save::ensure_directory(dir));
    std::remove((dir + "/shares.json").c_str());
    std::string asked;
    bool opens = false;
    const orion::SmbLister check = [&](const hui::sys::SmbLogin &login, const std::string &folder,
                                       int, std::size_t, std::vector<hui::sys::SmbEntry> *,
                                       std::string *error)
    {
        asked = login.server + "|" + login.share + "|" + folder + "|" + login.password;
        if (!opens)
            *error = "Session setup failed (STATUS_ACCOUNT_RESTRICTION)";
        return opens;
    };
    const std::string body = "smb_address=%5C%5Cmedia-pc%5CGames.&smb_user=me&smb_password=";
    const std::string post =
        "POST /smb HTTP/1.1\r\nContent-Length: " + std::to_string(body.size()) + "\r\n\r\n" + body;
    bool saved = false;
    bool shares = true;
    const std::string refused = orion::answer_key_request(post, dir, &saved, &shares, &check);
    EXPECT_EQ(asked, "media-pc|Games||"); // the full stop typed after it is gone
    EXPECT_FALSE(shares);
    EXPECT_TRUE(orion::load_shares(dir).empty());
    EXPECT_NE(refused.find("empty password"), std::string::npos);
    opens = true;
    orion::answer_key_request(post, dir, &saved, &shares, &check);
    EXPECT_TRUE(shares);
    EXPECT_EQ(orion::load_shares(dir).size(), 1u);
}

// GET /logs: ORION's logs as a ZIP to save, the newest part of a long one,
// and never the keys.
TEST(KeyPage, HandsOverTheLogsWithoutTheKeys)
{
    const std::string dir = ::testing::TempDir() + "orion-key-page-logs";
    ASSERT_TRUE(save::ensure_directory(dir));
    ASSERT_TRUE(save::write_atomic(dir + "/boot.txt", "booted\n").empty());
    ASSERT_TRUE(save::write_atomic(dir + "/boot-before.txt", "crashed\n").empty());
    ASSERT_TRUE(
        save::write_atomic(dir + "/art.txt", std::string(600u << 10, 'a') + "end\n").empty());
    ASSERT_TRUE(orion::write_service_key(dir, orion::kSteamGridDb, "secret-key").empty());
    bool saved = true;
    const std::string answer =
        orion::answer_key_request("GET /logs HTTP/1.1\r\nHost: x\r\n\r\n", dir, &saved);
    EXPECT_FALSE(saved);
    EXPECT_EQ(answer.rfind("HTTP/1.1 200 OK", 0), 0u);
    EXPECT_NE(answer.find("Content-Type: application/zip"), std::string::npos);
    EXPECT_NE(answer.find("filename=\"orion-logs.zip\""), std::string::npos);
    EXPECT_EQ(answer.find("secret-key"), std::string::npos);
    const std::string zip = answer.substr(answer.find("\r\n\r\n") + 4);
    std::vector<std::string> names;
    std::string art;
    std::string error;
    ASSERT_TRUE(unzip(
        zip,
        [&](const std::string &name, std::string_view data)
        {
            names.push_back(name);
            if (name == "orion-logs/art.txt")
                art = std::string(data);
            return true;
        },
        &error))
        << error;
    EXPECT_NE(std::find(names.begin(), names.end(), "orion-logs/boot.txt"), names.end());
    EXPECT_NE(std::find(names.begin(), names.end(), "orion-logs/boot-before.txt"), names.end());
    EXPECT_EQ(std::find(names.begin(), names.end(), "orion-logs/keys.txt"), names.end());
    EXPECT_LT(art.size(), 520u << 10);
    EXPECT_EQ(art.rfind("(the first ", 0), 0u);
    EXPECT_EQ(art.substr(art.size() - 4), "end\n");
    // The page links to it.
    EXPECT_NE(orion::answer_key_request("GET / HTTP/1.1\r\n\r\n", dir, &saved).find("/logs"),
              std::string::npos);
}

// Where the launch helper may not write in ORION's data folder, its log is in
// ORION's own: it goes along, beside one from before.
TEST(KeyPage, HandsOverTheHelpersLogFromOrionsFolder)
{
    const std::string dir = ::testing::TempDir() + "orion-key-page-helper";
    const std::string app = dir + "/app";
    std::filesystem::remove_all(dir);
    ASSERT_TRUE(save::ensure_directory(dir));
    ASSERT_TRUE(save::ensure_directory(app));
    ASSERT_TRUE(save::write_atomic(app + "/launch-helper.txt", "started\n").empty());
    ASSERT_TRUE(save::write_atomic(app + "/play-log.txt", "1 2 PPSA90108\n").empty());
    std::map<std::string, std::string> files;
    const auto unpack = [&]()
    {
        files.clear();
        std::string error;
        EXPECT_TRUE(unzip(
            orion::logs_zip(dir, app),
            [&](const std::string &name, std::string_view data)
            {
                files[name] = std::string(data);
                return true;
            },
            &error))
            << error;
    };
    unpack();
    EXPECT_EQ(files["orion-logs/launch-helper-own-folder.txt"], "started\n");
    EXPECT_EQ(files.count("orion-logs/launch-helper.txt"), 0u);
    EXPECT_EQ(files.count("orion-logs/play-log.txt"), 0u); // what was played is no log
    ASSERT_TRUE(save::write_atomic(dir + "/launch-helper.txt", "earlier\n").empty());
    unpack();
    EXPECT_EQ(files["orion-logs/launch-helper-own-folder.txt"], "started\n");
    EXPECT_EQ(files["orion-logs/launch-helper.txt"], "earlier\n");
    std::filesystem::remove_all(dir);
}

// What a page shows: its texts between the tags. What says how it looks and
// moves is no text of it.
std::vector<std::string> texts_of(std::string html)
{
    for (const auto &[begin, end] :
         {std::pair<std::string, std::string>{"<style>", "</style>"}, {"<script>", "</script>"}})
    {
        for (std::size_t at = html.find(begin); at != std::string::npos; at = html.find(begin))
            html.erase(at, html.find(end, at) + end.size() - at);
    }
    // Nothing is said in a field, where a phone cuts it.
    EXPECT_EQ(html.find("placeholder"), std::string::npos);
    std::vector<std::string> texts;
    for (std::size_t at = html.find('<'); at != std::string::npos; at = html.find('<', at))
    {
        const std::size_t close = html.find('>', at);
        at = html.find('<', close);
        const std::string text = html.substr(close + 1, at - close - 1);
        if (text.find_first_not_of(" \r\n") != std::string::npos)
            texts.push_back(text);
    }
    return texts;
}

// Everything the page can say, in an order in which each thing happens: what
// it shows before anything is set, after each form, and where there is none.
std::vector<std::vector<std::string>> all_it_says(const std::string &dir,
                                                  const i18n::Language *language)
{
    std::remove((dir + "/shares.json").c_str());
    std::remove((dir + "/keys.txt").c_str());
    std::string trouble = "Session setup failed (STATUS_ACCOUNT_RESTRICTION)";
    const orion::SmbLister check = [&trouble](const hui::sys::SmbLogin &, const std::string &, int,
                                              std::size_t, std::vector<hui::sys::SmbEntry> *,
                                              std::string *error)
    {
        *error = trouble;
        return trouble.empty();
    };
    std::vector<std::vector<std::string>> said;
    const auto ask = [&](const std::string &request, const std::string &where)
    {
        bool saved = false;
        bool shares = false;
        const std::string answer =
            orion::answer_key_request(request, where, &saved, &shares, &check, language);
        said.push_back(texts_of(answer.substr(answer.find("\r\n\r\n") + 4)));
    };
    const auto post =
        [&](const std::string &path, const std::string &form, const std::string &headers = "")
    { ask("POST " + path + " HTTP/1.1\r\n" + headers + "\r\n" + form, dir); };
    ask("GET / HTTP/1.1\r\n\r\n", dir);
    ask("GET /elsewhere HTTP/1.1\r\n\r\n", dir);
    ask("DELETE /key HTTP/1.1\r\n\r\n", dir);
    post("/key", "steamgriddb=a", "Origin: https://elsewhere.example\r\n");
    post("/key", "steamgriddb=abc");
    post("/key", "other=1");
    post("/key", "steamgriddb=");
    post("/key", "steamgriddb=a%0Ab");
    post("/romm", "romm_url=http%3A%2F%2F192.168.1.20%3A8080");
    post("/romm", "romm_code=AB12");
    post("/romm", "romm_url=not%20an%20address");
    post("/romm", "romm_url=");
    orion::write_service_key(dir, orion::kRommToken, "token");
    post("/smb", "smb_address=nas");
    post("/smb", "smb_address=%5C%5Cnas%5Cgames");
    trouble = "no answer";
    post("/smb", "smb_address=%5C%5Cnas%5Cgames");
    trouble.clear();
    post("/smb", "smb_address=%5C%5Cnas%5Cgames");
    // Nowhere to keep anything.
    const std::string nowhere = dir + "/keys.txt/none";
    ask("POST /key HTTP/1.1\r\n\r\nsteamgriddb=abc", nowhere);
    ask("POST /romm HTTP/1.1\r\n\r\nromm_url=http%3A%2F%2F192.168.1.20%3A8080", nowhere);
    ask("POST /smb HTTP/1.1\r\n\r\nsmb_address=%5C%5Cnas%5Cgames", nowhere);
    return said;
}

// The page is ORION's too: opened from a QR code on a German screen, all of
// it is German. It was in English in every language.
TEST(KeyPage, IsInTheLanguageOrionIsIn)
{
    const std::string dir = ::testing::TempDir() + "orion-key-page-languages";
    ASSERT_TRUE(save::ensure_directory(dir));
    const std::vector<std::vector<std::string>> english = all_it_says(dir, nullptr);
    // Each line on what became of a form is there: the third text after the
    // tabs' names, where a page has one.
    std::string all;
    for (const std::vector<std::string> &page : english)
    {
        for (const std::string &text : page)
            all += text + "\n";
    }
    for (const char *line :
         {"Now: no key yet.",
          "Now: a key is set.",
          "Saved. ORION uses it from now on.",
          "The key is removed.",
          "Nothing was sent.",
          "Now: no server.",
          "Saved.\n",
          "Saved. ORION is pairing now: watch the console.",
          "Now: http://192.168.1.20:8080, not paired yet.",
          "Now: http://192.168.1.20:8080, paired.",
          "That is not an address RomM can be reached at.",
          "That is not a share's address: \\\\server\\share, or smb://server/share",
          "Could not open \\\\nas\\games: Windows lets no one in",
          "Could not open \\\\nas\\games: no answer\n",
          "Now: none.",
          "Now: \\\\nas\\games.",
          "It opened, and it is added.",
          "Could not save the key: a key is one line",
          "Could not save the key: ",
          "Could not save it: ",
          "Could not save the network drive",
          "Not here: try the address alone.",
          "Only the form is taken.",
          "Only this page's own forms are taken."})
        EXPECT_NE(all.find(line), std::string::npos) << line << "\n" << all;

    orion::LanguageLibrary languages;
    languages.load(HUI_SOURCE_DIR "/assets/lang", "");
    for (const char *code : {"de", "es", "hu", "pt-BR", "sv", "ja", "zh-Hans"})
    {
        const i18n::Language *language = languages.pick(code, "");
        ASSERT_NE(language, nullptr) << code;
        const std::vector<std::vector<std::string>> said = all_it_says(dir, language);
        ASSERT_EQ(said.size(), english.size());
        const auto has = [&](const std::string &part)
        {
            for (const std::vector<std::string> &page : said)
            {
                if (std::any_of(page.begin(), page.end(), [&](const std::string &text)
                                { return text.find(part) != std::string::npos; }))
                    return true;
            }
            return false;
        };
        // To the end of the sentence: why a drive did not open, and what to do.
        // A Chinese colon is as wide as a character, with no space behind it.
        const std::string colon = std::string_view(code) == "zh-Hans" ? "：" : ": ";
        EXPECT_TRUE(has(colon + i18n::tr_in(language, "no answer"))) << code;
        EXPECT_TRUE(has(colon + i18n::tr_in(language, orion::share_hint("ACCOUNT_RESTRICTION")) +
                        i18n::full_stop_in(language)))
            << code;
        EXPECT_TRUE(has(colon + i18n::tr_in(language, "a key is one line"))) << code;
        for (std::size_t page = 0; page < said.size(); ++page)
        {
            ASSERT_EQ(said[page].size(), english[page].size()) << code << ", page " << page;
            for (std::size_t i = 0; i < said[page].size(); ++i)
            {
                const std::string &text = english[page][i];
                if (text != "ORION" && text != "ORION Media Center" && text != "RomM")
                    EXPECT_NE(said[page][i], text) << code << ", page " << page;
                EXPECT_EQ(said[page][i].find('{'), std::string::npos) << said[page][i];
            }
        }
        // It says so itself, for the phone's own reader and translator.
        bool saved = false;
        EXPECT_NE(orion::answer_key_request("GET / HTTP/1.1\r\n\r\n", dir, &saved, nullptr, nullptr,
                                            language)
                      .find(std::string("<html lang=\"") + code + "\">"),
                  std::string::npos);
    }
}

// A language of the player's own is text on the page, whatever is in it.
TEST(KeyPage, ALanguagesSignsAreText)
{
    const std::string dir = ::testing::TempDir() + "orion-key-page-signs";
    ASSERT_TRUE(save::ensure_directory(dir));
    i18n::Language own;
    own.code = "x\"y";
    own.strings["Save"] = "<b>\"Save\" & go</b>";
    own.strings["Password"] = "\"><script>";
    bool saved = false;
    const std::string page =
        orion::answer_key_request("GET / HTTP/1.1\r\n\r\n", dir, &saved, nullptr, nullptr, &own);
    EXPECT_NE(page.find("<button>&lt;b&gt;&quot;Save&quot; &amp; go&lt;/b&gt;</button>"),
              std::string::npos);
    EXPECT_NE(page.find("<label>&quot;&gt;&lt;script&gt;<input name=\"smb_password\""),
              std::string::npos);
    EXPECT_NE(page.find("<html lang=\"x&quot;y\">"), std::string::npos);
}

// As a browser does it: a spare connection that stays quiet, then the page
// on another. The page comes at once, and the quiet one is never answered
// (a browser takes an answer there for its next request: "Only the form is
// taken" on the first visit).
TEST(KeyPage, ServesThePagePastAQuietConnection)
{
    const std::string dir = ::testing::TempDir() + "orion-key-page-server";
    ASSERT_TRUE(save::ensure_directory(dir));
    orion::KeyPage page;
    int port = 0;
    for (int candidate = 39062; candidate < 39100 && port == 0; ++candidate)
    {
        if (page.start(dir, candidate))
            port = candidate;
    }
    ASSERT_NE(port, 0);
    const int quiet = connect_to(port);
    ASSERT_GE(quiet, 0);
    const int asking = connect_to(port);
    ASSERT_GE(asking, 0);
    const std::string get = "GET / HTTP/1.1\r\nHost: console\r\n\r\n";
    ASSERT_EQ(::send(asking, get.data(), get.size(), 0), static_cast<ssize_t>(get.size()));
    const std::string answer = read_all(asking);
    EXPECT_EQ(answer.rfind("HTTP/1.1 200 OK", 0), 0u);
    ::close(asking);
    // The quiet one: closed when the page stops, with nothing said.
    page.stop();
    EXPECT_TRUE(read_all(quiet).empty());
    ::close(quiet);
}

// Another language chosen while the page is open is the next answer's.
TEST(KeyPage, SpeaksTheLanguageItWasGivenLast)
{
    const std::string dir = ::testing::TempDir() + "orion-key-page-speaks";
    ASSERT_TRUE(save::ensure_directory(dir));
    i18n::Language own;
    own.code = "xx";
    own.strings["Save"] = "Keep it";
    orion::KeyPage page;
    const int port = hui::testing::free_port();
    ASSERT_TRUE(page.start(dir, port));
    const auto ask = [port]()
    {
        const int asking = connect_to(port);
        const std::string get = "GET / HTTP/1.1\r\nHost: console\r\n\r\n";
        EXPECT_EQ(::send(asking, get.data(), get.size(), 0), static_cast<ssize_t>(get.size()));
        const std::string answer = read_all(asking);
        ::close(asking);
        return answer;
    };
    EXPECT_NE(ask().find("<button>Save</button>"), std::string::npos);
    page.speak(&own);
    EXPECT_NE(ask().find("<button>Keep it</button>"), std::string::npos);
    page.speak(nullptr);
    EXPECT_NE(ask().find("<button>Save</button>"), std::string::npos);
    page.stop();
}

} // namespace
} // namespace hui
