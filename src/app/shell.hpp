// ORION Media Center - The shell: switches between designs and draws shared chrome.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "app/concept.hpp"
#include "core/tween.hpp"
#include "gfx/uploads.hpp"

#include "library/animation.hpp"
#include "library/icon.hpp"
#include "library/pictures.hpp"

#include <atomic>
#include <cstddef>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace hui::gfx
{
class Renderer;
}

namespace hui::app
{

// What the app knows of itself, told before a design is made: some of what a
// design does with it, it does once, as it is made or in its first frame (the
// library removes the files of the update it came from, and shows a new player
// around instead of telling them what is new).
struct AppFacts
{
    std::string version = {}; // Context::version
    bool christmas = false;   // Context::christmas
};

// Owns every design and shows one at a time.
//
//   L1 / R1    previous / next design (cross-fade and slide)
//   touchpad   info panel: what the design demonstrates and where its code is
//
// Everything else goes to the active design, and these too where there is but
// one: nothing to switch, and no gallery to explain. The shell also keeps the
// settings on disk and feeds the telemetry the designs may display.
class Shell
{
  public:
    // designs is what L1/R1 cycles through; with a single design there is no
    // switch and no design banner.
    Shell(const ui::Fonts &fonts, const demo::Catalog &catalog, const library::Library &library,
          std::string data_root, std::uint32_t glass_texture,
          std::span<const ConceptFactory> designs = concept_registry(), AppFacts facts = {});

    static Settings load_settings(const std::string &data_root);
    // True once a design asked for the app to close (see Context).
    bool exit_requested() const
    {
        return context_.exit_requested;
    }
    // Pictures the designs found, or try on, since the last call.
    std::vector<library::NewIcon> take_new_icons()
    {
        return std::exchange(context_.new_icons, {});
    }
    // What the designs want of the titles' pictures this frame, for
    // library::Pictures::update. The covers that came into view are handed
    // over once; the lists are the context's own, good until the next update.
    library::Pictures::Wishes take_picture_wishes()
    {
        library::Pictures::Wishes wishes;
        wishes.icons = std::exchange(context_.wanted_icons, {});
        wishes.in_view = context_.covers_in_view;
        wishes.sharp = context_.sharp_icons;
        wishes.wide = context_.wide_icons;
        wishes.full = context_.full_covers;
        wishes.disc = context_.disc_wanted;
        wishes.machine = context_.machine_wanted;
        return wishes;
    }
    // Full covers downloaded since the last call (title id, path).
    std::vector<std::pair<std::string, std::string>> take_new_full_covers()
    {
        return std::exchange(context_.new_full_covers, {});
    }
    // The song the music plays now, for the designs (Context::now_playing).
    void set_now_playing(const std::string &song)
    {
        if (context_.now_playing != song)
            context_.now_playing = song;
    }
    // True once since a design asked for the next song.
    bool take_skip_song()
    {
        return std::exchange(context_.skip_song, false);
    }
    // Straight to a place, for a program that tests ORION (Context::go_to).
    void go(std::string place)
    {
        context_.go_to = std::move(place);
    }
    // True once since a design asked for the emulators to be scanned again.
    bool take_rescan_request()
    {
        return std::exchange(context_.rescan_requested, false);
    }
    // Whether a search that was asked for is still to be done or under way
    // (Context::rescan_running), told before each update while one is.
    void set_rescan_running(bool running)
    {
        context_.rescan_running = running;
    }
    // The apps a search for the emulators' games leaves out.
    const std::unordered_set<std::string> &apps_gone() const
    {
        return context_.apps_gone;
    }
    bool take_registered_change()
    {
        return std::exchange(context_.registered_changed, false);
    }
    const std::string &title_music() const
    {
        return context_.title_music;
    }
    bool take_custom_art_change()
    {
        return std::exchange(context_.custom_art_changed, false);
    }
    std::vector<std::pair<std::string, std::string>> take_new_names()
    {
        return std::exchange(context_.new_names, {});
    }
    bool take_machines_change()
    {
        return std::exchange(context_.machines_changed, false);
    }
    bool take_kinds_change()
    {
        return std::exchange(context_.kinds_changed, false);
    }
    std::vector<std::string> take_installed_games()
    {
        return std::exchange(context_.installed_games, {});
    }
    std::vector<std::pair<std::string, std::string>> take_downloaded_games()
    {
        return std::exchange(context_.downloaded_games, {});
    }

    void update(const InputFrame &input, float dt);
    // Queues this frame's layers; the caller presents them.
    void compose(gfx::Renderer &renderer);
    // Records the active design's frame without rendering it. A console draws
    // every frame; a tour on a PC only renders its pictures, so it calls this
    // on the other frames to keep draw-time work (lazy text layout) honest.
    void rehearse();

    // Sounds and rumble requested during the last update.
    const Feedback &feedback() const
    {
        return feedback_;
    }
    audio::SoundSet sound_set() const;
    gfx::Color accent() const;

    const Settings &settings() const
    {
        return settings_;
    }
    // True once after the settings changed: apply volumes, button swap, ...
    bool take_settings_changed();

    Telemetry &telemetry()
    {
        return telemetry_;
    }

    // ---- for the tour and tests ----
    std::size_t concept_count() const
    {
        return concepts_.size();
    }
    std::size_t current() const
    {
        return current_;
    }
    const Concept &concept_at(std::size_t index) const
    {
        return *concepts_[index];
    }
    // animate = false switches at once (and still restarts the entrance).
    void show(std::size_t index, bool animate);
    void set_info_open(bool open);
    // Drops the switcher banner at once (the tour keeps it out of pictures).
    void hide_banner()
    {
        banner_ = 0.0f;
        banner_show_.snap(0.0f);
    }
    bool transitioning() const
    {
        return transition_.running;
    }
    // The picture read for Context::backdrop_path, until upload_backdrop()
    // has taken it.
    const library::Image &backdrop_read() const
    {
        return backdrop_.image;
    }
    // The pictures read for Context::backdrop_path and wallpaper_path go to
    // the graphics chip, a frame's part of them: once a frame, by compose().
    void upload_backdrop(gfx::Textures &textures);
    // Whether the player's own background is there, or none is to come: what
    // a design would show without it until then is not theirs.
    bool wallpaper_ready() const
    {
        return context_.wallpaper_path.empty() ||
               (!wallpaper_.decoding.empty() && wallpaper_.shown == wallpaper_.decoding);
    }

    ~Shell();
    Shell(const Shell &) = delete;
    Shell &operator=(const Shell &) = delete;

  private:
    void record(Frame &frame, const Concept &design, float opacity, float dx, float scale);
    // A large picture read and decoded on a thread of its own (a 4K PNG
    // takes a while), then uploaded by compose().
    struct PictureLoad
    {
        std::thread worker;
        std::atomic<bool> busy{false};
        std::atomic<bool> cancel{false}; // another picture is wanted: the worker stops
        std::mutex mutex;
        std::string decoding; // what the worker was asked for (path and version)
        library::Image image; // what it made, waiting for compose()
        std::string made;     // ... and for which request
        bool ready = false;
        // A picture that moves (library/animation.hpp): the worker queues
        // its frames (and their delays) as it decodes them, compose() makes
        // each a texture and lets its pixels go.
        bool moving = false;
        bool moving_done = false; // the worker queued its last frame
        std::deque<std::pair<library::Image, int>> frames;
        std::size_t frame_bytes = 0; // the pixels waiting in frames
        // The main thread's side, no lock: the frames' textures so far and
        // which shows (advanced by update()).
        std::vector<std::uint32_t> textures;
        library::AnimationClock clock;
        // On its way up, in as many frames as it takes: the picture, or the
        // next frame of one that moves.
        library::Image going_up;
        int going_up_delay = 0;
        gfx::RisingTexture rising;
        bool moves = false;                 // ... it is one that moves
        bool replaces = false;              // ... the first of another request:
        std::string coming;                 // this one, once it is whole
        std::string shown;                  // the request the texture holds
        std::vector<std::uint32_t> retired; // freed a frame later: lists may still use them
    };
    // may_move: an animated GIF or WebP plays (the player's own background);
    // otherwise its first frame is the picture.
    void load_picture(PictureLoad &load, const std::string &path, int version, int size,
                      bool may_move);
    static bool stream_frames(PictureLoad &load, const std::string &bytes,
                              const library::AnimationPlan &plan, const std::string &wanted,
                              bool bounded);
    // Sends what was made, as much as the frame has room for; with let_go,
    // frees the texture instead.
    static void upload_picture(PictureLoad &load, gfx::Textures &textures, bool let_go,
                               std::uint32_t *texture, float *aspect, library::PictureTones *tones);
    void load_backdrop();
    void draw_chrome();
    void save_settings();

    ui::Fonts fonts_;
    std::string data_root_;
    Settings settings_;
    Telemetry telemetry_;
    Context context_;
    std::vector<std::unique_ptr<Concept>> concepts_;
    std::size_t current_ = 0;
    std::size_t previous_ = 0;
    int direction_ = 1;
    tween::Timer transition_;
    Frame frames_[2];
    gfx::DrawList chrome_;
    Feedback feedback_;
    std::uint32_t glass_texture_ = 0;
    float banner_ = 0.0f; // seconds the switcher banner stays up
    tween::Spring banner_show_;
    bool info_open_ = false;
    tween::Spring info_show_;
    bool settings_changed_ = true; // applied once at start-up
    float save_delay_ = 0.0f;      // > 0: a save is pending
    bool welcomed_ = false;
    // The pictures Context::backdrop_path and wallpaper_path name.
    PictureLoad backdrop_;
    PictureLoad wallpaper_;
};

} // namespace hui::app
