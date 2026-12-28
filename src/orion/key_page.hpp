// ORION Media Center - The key page: ORION's SteamGridDB key typed on a phone or PC.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/i18n.hpp"
#include "orion/shares.hpp"

#include <atomic>
#include <string>
#include <string_view>
#include <thread>

namespace hui::orion
{

// The port the page answers on, while ORION is open: http://<console>:9062.
inline constexpr int kKeyPagePort = 9062;

// The answer to one HTTP request (the whole response, headers and all).
// GET shows the form, GET /logs ORION's logs as a ZIP (logs_zip); a POST
// of "steamgriddb=<key>" to /key saves the key
// in <state_dir>/keys.txt (orion/steamgriddb.hpp) and sets *saved. The key
// is never written back into a page. An empty request gets an empty answer:
// nothing is sent. Exposed for tests.
// A POST of "smb_address", "smb_user" and "smb_password" to /smb adds a
// network drive (orion/shares.hpp) and sets *shares.
// With `check`, a network drive is signed in to and its folder listed
// before it is kept; one that cannot be opened is not, and the page says why.
// The page is in `language` (nullptr: English).
std::string answer_key_request(std::string_view request, const std::string &state_dir, bool *saved,
                               bool *shares = nullptr, const SmbLister *check = nullptr,
                               const i18n::Language *language = nullptr);

// ORION's logs from state_dir as a ZIP for the player to attach to a bug
// report: the files named in kLogFiles (never keys.txt or anything holding a
// key or token), each its newest 512 KB. From ORION's own folder what ORION
// is (param.json) and the launch helper's log, where the helper keeps it when
// it may not write in state_dir.
std::string logs_zip(const std::string &state_dir, const std::string &app_dir = "/app0");

// Whether a request has its headers and as much body as they announce.
bool request_complete(std::string_view request);
// Whether a form came from this page itself: a browser names the page a
// form was sent from (Origin), and it must be the address the request came
// to (Host), in numbers. A request that names none (not a browser's form
// from elsewhere) passes.
bool form_from_this_page(std::string_view request);

// One form field's value from an x-www-form-urlencoded body, decoded; false
// when the field is not there.
bool form_value(std::string_view body, std::string_view name, std::string *value);

// The console's address on the local network ("192.168.1.30"), or empty.
// Asked of the system's routing (a UDP socket aimed outward sends nothing).
std::string local_address();

// The page's server, on a thread of its own: every open connection read at
// once, and one that stays quiet dropped, so a browser's spare connections
// cannot hold it.
//
//   KeyPage page;
//   page.start("/data/orion");
//   ...every frame: if (page.take_saved()) re-read the key
class KeyPage
{
  public:
    KeyPage() = default;
    ~KeyPage();
    KeyPage(const KeyPage &) = delete;
    KeyPage &operator=(const KeyPage &) = delete;

    // How a network drive is tried before it is added (sys::smb_list); set
    // before start().
    void set_share_check(SmbLister check)
    {
        check_ = std::move(check);
    }
    // The language the page is in from its next answer on (nullptr: English),
    // while it runs too. It must outlive the page, or the next one given.
    void speak(const i18n::Language *language)
    {
        language_ = language;
    }
    // False when the port cannot be had (another app holds it).
    bool start(std::string state_dir, int port = kKeyPagePort);
    void stop();
    bool running() const
    {
        return running_.load();
    }
    // True once after a key was saved from the page.
    bool take_saved()
    {
        return saved_.exchange(false);
    }
    // True once after a network drive was added from the page.
    bool take_shares_changed()
    {
        return shares_.exchange(false);
    }

  private:
    void serve(int listener, std::string state_dir);

    std::thread worker_;
    std::atomic<bool> running_{false};
    std::atomic<bool> stopping_{false};
    std::atomic<bool> saved_{false};
    std::atomic<bool> shares_{false};
    std::atomic<const i18n::Language *> language_{nullptr};
    SmbLister check_;
};

} // namespace hui::orion
