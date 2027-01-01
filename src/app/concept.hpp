// ORION Media Center - The contract between the shell and one UI design.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "audio/cues.hpp"
#include "core/input.hpp"
#include "core/settings.hpp"
#include "demo/catalog.hpp"
#include "gfx/backdrop_spec.hpp"
#include "gfx/draw_list.hpp"
#include "library/library.hpp"
#include "ui/feedback.hpp"
#include "ui/fonts.hpp"

#include <utility>
#include <string>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <unordered_set>
#include <vector>

namespace hui::app
{

// What a design asks the platform to do this frame besides drawing: sounds
// and controller rumble. The shell plays the cues with the design's sound set.
// It lives in the kit (ui/feedback.hpp) so components can ask for both too.
using Feedback = ui::Feedback;

// Live numbers about the app itself, for designs that show real data.
struct Telemetry
{
    static constexpr std::size_t kHistory = 240;
    std::array<float, kHistory> frame_ms{}; // ring buffer, newest at head - 1
    std::size_t head = 0;
    float fps = 0.0f;
    float average_ms = 0.0f;
    std::size_t draw_calls = 0;
    std::size_t instances = 0;
    int voices = 0;      // sounds playing now
    double uptime = 0.0; // seconds since the app opened

    void push(float ms)
    {
        frame_ms[head] = ms;
        head = (head + 1) % kHistory;
    }
    // age 0 is the newest frame.
    float sample(std::size_t age) const
    {
        return frame_ms[(head + kHistory - 1 - age % kHistory) % kHistory];
    }
};

// Long-lived services a design receives when it is created.
struct Context
{
    const ui::Fonts &fonts;
    const demo::Catalog &catalog;
    // The titles installed on the console (library/library.hpp).
    const library::Library &library;
    const Telemetry &telemetry;
    // Live settings. A design that edits them sets settings_changed; the app
    // applies the change (volumes, button swap, ...) and saves it.
    Settings &settings;
    bool settings_changed = false;
    // A design that needs the app gone (to hand the console to another
    // title) sets this; the app closes itself cleanly on the next frame.
    bool exit_requested = false;
    // Pictures a design found while running, or tries on: the app loads them
    // as it loaded the scan's icons (see Shell::take_new_icons).
    std::vector<library::NewIcon> new_icons = {};
    // What a design wants of the titles' pictures; the app sees to it
    // (library/pictures.hpp, Shell::take_picture_wishes).
    // Titles whose icon a design is about to show (ids): games for an
    // emulator get their picture uploaded only then.
    std::vector<std::string> wanted_icons = {};
    // The games whose covers are in view or near it now, by their place in
    // library.titles, whole each frame: the app keeps these whatever else
    // it lets go to make room.
    std::vector<int> covers_in_view = {};
    // Titles a design shows large right now (ids): the app keeps sharp
    // copies of their pictures, and only theirs. The first is seen to first,
    // here and in the two lists below: what the player looks at.
    std::vector<std::string> sharp_icons = {};
    // Titles a tab of wide covers shows now: their wide copies, and only
    // theirs.
    std::vector<std::string> wide_icons = {};
    // Titles whose case's full cover a design shows now (3D cases): the app
    // keeps their textures, and only theirs.
    std::vector<std::string> full_covers = {};
    // Full covers a design downloaded (title id, path): the app attaches
    // them to their titles (Title::full_cover).
    std::vector<std::pair<std::string, std::string>> new_full_covers = {};
    // The picture of a disc or cartridge a design shows now, or the one
    // printed on it (a file; empty for none): the app keeps its texture in
    // library.disc_texture.
    std::string disc_wanted = {};
    // The machine that disc or cartridge goes into (its name, by
    // orion/machine_pictures.hpp; empty for none): the app keeps its picture
    // in library.machine_texture.
    std::string machine_wanted = {};
    // Where a program that tests ORION wants it to be ("settings/RomM",
    // orion/test_mode.hpp), empty for nowhere: the design goes there on its
    // next update and takes the wish away.
    std::string go_to = {};
    // This app's version (param.json's contentVersion, "01.000.010"); empty
    // when unknown (a PC).
    std::string version = {};
    // Christmas (orion::christmas_season), as the app decides it: by the
    // clock on a console, only when asked on a PC, so pictures stay the same.
    bool christmas = false;
    // A design that wants the emulators and their games found again (Settings,
    // Scan for emulators) sets this; the app takes the request before the
    // next update, searches (a console on a thread of its own, over many
    // frames) and bumps library.generation when the games are in.
    bool rescan_requested = false;
    // The app's word on that: a search it was asked for is still to be done
    // or under way. A new generation meanwhile is something else's (a title
    // renamed, a game downloaded), not yet the search's.
    bool rescan_running = false;
    // The apps the console has no longer since the library was read, by title
    // ID. They stay in library.titles until ORION opens again: the app leaves
    // them out of a search for the emulators' games. A design keeps the set.
    std::unordered_set<std::string> apps_gone = {};
    // A design that found the system's registered titles changed
    // (orion/registered_titles.hpp) sets this; the app merges them between
    // frames and bumps library.generation.
    bool registered_changed = false;
    // A design that changed the player's own pictures (<state>/custom-art)
    // sets this; the app applies them between frames (library::apply_custom_art).
    bool custom_art_changed = false;
    // The music of the focused title, a file to play over the playlist
    // (audio/title_music.hpp), or empty for none. A design sets it each frame.
    std::string title_music = {};
    // Titles the player renamed (id, name; empty: its own again): the app
    // applies them between frames and bumps library.generation.
    std::vector<std::pair<std::string, std::string>> new_names = {};
    // The player gave a title a built-in label (GAME, PS4, HOMEBREW, MEDIA)
    // or took one away: the app applies the kinds they give between frames
    // (library::apply_kinds) and bumps library.generation.
    bool kinds_changed = false;
    // The player chose the console titles were made for: the app applies it
    // (library::apply_machines) and bumps library.generation.
    bool machines_changed = false;
    // PS5 games just installed where ShadowMountPlus looks (the folder or the
    // image of each): the app lists them between frames (library::add_titles)
    // and bumps library.generation.
    std::vector<std::string> installed_games = {};
    // Games just downloaded that the library does not list yet (their file,
    // their name): the app adds them between frames and bumps
    // library.generation, without scanning everything again.
    std::vector<std::pair<std::string, std::string>> downloaded_games = {};
    // The song the background music plays now (its file name), set by the
    // app every frame; a design that wants the next one sets skip_song.
    std::string now_playing = {};
    bool skip_song = false;
    // A large picture a design wants behind it (a PNG path; empty for none).
    // The shell decodes it off the main thread and uploads it; backdrop_shown
    // says which picture backdrop_texture holds (it lags behind a change).
    // Neither of its sides is more than backdrop_size: home-screen pictures
    // are 3840 x 2160, of which a third is enough under a veil, at a ninth of
    // the memory.
    std::string backdrop_path = {};
    int backdrop_size = 1280;
    std::string backdrop_shown = {};
    std::uint32_t backdrop_texture = 0;
    float backdrop_aspect = 16.0f / 9.0f;
    library::PictureTones backdrop_tones = {}; // where it fills the screen
    // The player's own picture in place of the sky, the same way: empty
    // frees it. A new wallpaper_version reads the same file again (a picture
    // replaced under the same name).
    std::string wallpaper_path = {};
    int wallpaper_version = 0;
    std::uint32_t wallpaper_texture = 0;
    float wallpaper_aspect = 16.0f / 9.0f;
    library::PictureTones wallpaper_tones = {}; // one that moves: of its frames so far
};

// One frame of a design, back to front:
//   backdrop  -> scene -> [glass capture] -> overlay -> post
struct Frame
{
    gfx::BackdropSpec backdrop; // procedural shader behind everything
    gfx::DrawList scene;        // the screen itself
    gfx::DrawList overlay;      // dialogs and drawers, above the glass capture
    gfx::BackdropSpec post;     // optional overlay shader (scanlines, vignette)
    // Set glass to have the backdrop and scene blurred into glass_texture
    // before the overlay is drawn; overlay.glass(glass_texture, ...) then
    // paints frosted panels.
    bool glass = false;
    std::uint32_t glass_texture = 0;

    void reset()
    {
        backdrop = {};
        post = {};
        scene.clear();
        overlay.clear();
        glass = false;
    }
};

// One scripted input for the automated tour (host snapshots and the console
// validation run): wait, optionally save a picture, then send the input.
struct TourStep
{
    float wait = 0.5f;       // seconds before the step acts
    std::uint32_t press = 0; // action bits pressed for one frame
    Direction nav = Direction::none;
    const char *capture = nullptr; // picture name suffix, taken after the wait
    float stick_x = 0.0f;          // left stick held during the wait
    float stick_y = 0.0f;
    std::uint32_t hold = 0; // action bits held during the wait
    float trigger_l = 0.0f; // analog triggers held during the wait
    float trigger_r = 0.0f;
    float stick2_x = 0.0f; // right stick across, held during the wait
};

struct ConceptInfo
{
    const char *id;      // short, lowercase: file names and logs
    const char *name;    // shown in the switcher
    const char *tagline; // one line: what the design is for
    const char *source;  // repository path of its implementation
    audio::SoundSet sounds = audio::SoundSet::glass;
    gfx::Color accent;                       // light bar and shell chrome
    std::span<const char *const> techniques; // listed in the info panel
};

// A complete, self-contained UI design. Among others the shell owns the L1/R1
// switch and the touchpad info panel; every other input reaches the active
// design, and one that is alone in its app (ORION's library) gets them all.
class Concept
{
  public:
    virtual ~Concept() = default;
    virtual const ConceptInfo &info() const = 0;
    // The design became the active one: restart its entrance animation.
    virtual void enter()
    {
    }
    virtual void update(const InputFrame &input, float dt, Feedback &feedback) = 0;
    // Must not change state: the shell may draw a design more than once per
    // frame (transitions, the glass copy).
    virtual void draw(Frame &frame) const = 0;
    // Inputs that show the design off; empty means "just look at it".
    virtual std::span<const TourStep> tour() const
    {
        return {};
    }
};

using ConceptFactory = std::unique_ptr<Concept> (*)(Context &context);

// Every design, in switcher order (src/concepts/registry.cpp).
std::span<const ConceptFactory> concept_registry();
// What ORION itself shows: its own screens only. The reference designs stay
// in concept_registry() for the tests and the PC tools.
std::span<const ConceptFactory> orion_registry();

} // namespace hui::app
