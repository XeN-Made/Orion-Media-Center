// ORION Media Center - The shell: switches between designs and draws shared chrome.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/shell.hpp"

#include "core/save_file.hpp"
#include "core/saver.hpp"
#include "library/icon.hpp"
#include "platform/ps5/system.hpp"
#include "ui/glyphs.hpp"
#include "ui/motion.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>

namespace hui::app
{

namespace
{

using gfx::Color;

constexpr float kTransitionSeconds = 0.5f;
constexpr float kBannerSeconds = 3.2f;
constexpr std::uint32_t kShellActions =
    action_bit(Action::page_prev) | action_bit(Action::page_next) | action_bit(Action::touch);

std::string settings_path(const std::string &data_root)
{
    return data_root + "/settings.bin";
}

} // namespace

Settings Shell::load_settings(const std::string &data_root)
{
    Settings settings;
    std::string data;
    if (save::read_file(settings_path(data_root), &data))
    {
        const save::Decoded decoded = save::decode(save::Kind::settings, data);
        if (!decoded.ok || !decode_settings(decoded.payload, &settings))
            sys::log("[HUI] settings unreadable (%s), using defaults", decoded.error.c_str());
    }
    return settings;
}

Shell::Shell(const ui::Fonts &fonts, const demo::Catalog &catalog, const library::Library &library,
             std::string data_root, std::uint32_t glass_texture,
             std::span<const ConceptFactory> designs, AppFacts facts)
    : fonts_(fonts), data_root_(std::move(data_root)), settings_(load_settings(data_root_)),
      context_{fonts_, catalog, library, telemetry_, settings_}, glass_texture_(glass_texture)
{
    context_.version = std::move(facts.version);
    context_.christmas = facts.christmas;
    for (ConceptFactory factory : designs)
        concepts_.push_back(factory(context_));
    if (!concepts_.empty())
    {
        current_ = static_cast<std::size_t>(settings_.concept_index) % concepts_.size();
        previous_ = current_;
        concepts_[current_]->enter();
    }
    banner_ = concepts_.size() > 1 ? kBannerSeconds : 0.0f;
}

audio::SoundSet Shell::sound_set() const
{
    return concepts_.empty() ? audio::SoundSet::glass : concepts_[current_]->info().sounds;
}

gfx::Color Shell::accent() const
{
    return concepts_.empty() ? Color::rgb(0xffffff) : concepts_[current_]->info().accent;
}

bool Shell::take_settings_changed()
{
    const bool changed = settings_changed_;
    settings_changed_ = false;
    return changed;
}

void Shell::save_settings()
{
    const std::string error =
        save::write_soon(settings_path(data_root_),
                         save::encode(save::Kind::settings, 1, encode_settings(settings_)));
    if (!error.empty())
        sys::log("[HUI] settings save failed: %s", error.c_str());
}

void Shell::show(std::size_t index, bool animate)
{
    if (concepts_.empty())
        return;
    index %= concepts_.size();
    if (index == current_)
        return;
    previous_ = current_;
    current_ = index;
    concepts_[current_]->enter();
    banner_ = kBannerSeconds;
    if (animate)
        transition_.start(settings_.reduced_motion ? 0.2f : kTransitionSeconds);
    else
        transition_.running = false;
    settings_.concept_index = static_cast<int>(current_);
    save_delay_ = 1.5f;
}

void Shell::set_info_open(bool open)
{
    info_open_ = open;
}

Shell::~Shell()
{
    for (PictureLoad *load : {&backdrop_, &wallpaper_})
    {
        load->cancel = true; // a worker waiting for room in its queue stops
        if (load->worker.joinable())
            load->worker.join();
    }
}

bool Shell::stream_frames(PictureLoad &load, const std::string &bytes,
                          const library::AnimationPlan &plan, const std::string &wanted,
                          bool bounded)
{
    // On the console the worker waits while this much is queued: the app's
    // heap is a fixed 128 MiB, and each frame leaves it once uploaded.
    constexpr std::size_t kQueued = 8u << 20;
    library::AnimationDecoder decoder;
    library::Image frame;
    int delay = 0;
    if (!decoder.open(bytes, plan.factor) || !decoder.next(&frame, &delay))
        return false;
    {
        const std::lock_guard<std::mutex> lock(load.mutex);
        load.image = library::Image();
        load.moving = true;
        load.moving_done = false;
        load.made = wanted;
        load.ready = true;
        // The first frame with the news, so compose() never has a frame
        // with neither the old picture nor the new one.
        load.frame_bytes += frame.rgba.size();
        load.frames.emplace_back(std::move(frame), delay);
    }
    int count = 1;
    while (count < library::kAnimationFrames && !load.cancel.load() && decoder.next(&frame, &delay))
    {
        while (bounded && !load.cancel.load())
        {
            {
                const std::lock_guard<std::mutex> lock(load.mutex);
                if (load.frame_bytes < kQueued)
                    break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(4));
        }
        if (load.cancel.load())
            break;
        const std::lock_guard<std::mutex> lock(load.mutex);
        load.frame_bytes += frame.rgba.size();
        load.frames.emplace_back(std::move(frame), delay);
        ++count;
    }
    {
        const std::lock_guard<std::mutex> lock(load.mutex);
        load.moving_done = true;
    }
    const std::string note = "backdrop moving: " + std::to_string(plan.width) + "x" +
                             std::to_string(plan.height) + ", " + std::to_string(count) +
                             " frames" + (load.cancel.load() ? " (stopped)" : "");
    sys::art_trace(note.c_str());
    return true;
}

void Shell::load_picture(PictureLoad &load, const std::string &path, int version, int size,
                         bool may_move)
{
    const std::string wanted = path + "\n" + std::to_string(version);
    // A moving picture decodes for as long as it has frames: a new choice
    // (or none) stops it rather than waiting for it.
    if (load.busy.load() && wanted != load.decoding)
        load.cancel = true;
    // Stopped half way and wanted after all, it is read again.
    if (path.empty() || load.busy.load() || (wanted == load.decoding && !load.cancel.load()))
        return;
    if (load.worker.joinable())
        load.worker.join();
    load.decoding = wanted;
    load.cancel = false;
    {
        const std::lock_guard<std::mutex> lock(load.mutex);
        load.frames.clear();
        load.frame_bytes = 0;
    }
    load.busy = true;
    const bool bounded = sys::on_console();
    const auto work = [&load, path, wanted, size, may_move, bounded]
    {
        std::string bytes;
        library::Image image;
        const bool read = save::read_file(path, &bytes, library::kAnimationFile);
        library::AnimationInfo info;
        library::AnimationPlan plan;
        // One that cannot fit the caps (library/animation.hpp) shows its
        // first frame, still; ORION's picture browser refuses those anyway.
        if (read && may_move && library::probe_animation(bytes, &info) &&
            library::plan_animation(info, &plan) == library::AnimationRefusal::none &&
            stream_frames(load, bytes, plan, wanted, bounded))
        {
            load.busy = false;
            return;
        }
        const bool ok = read && library::decode_png(bytes, size, &image);
        // Which pictures came in, in the console's step log.
        const std::string note =
            "backdrop " + path +
            (ok     ? ": " + std::to_string(image.width) + "x" + std::to_string(image.height)
             : read ? std::string(": not decoded (") + library::png_failure() + ")"
                    : std::string(": not read"));
        sys::art_trace(note.c_str());
        {
            const std::lock_guard<std::mutex> lock(load.mutex);
            load.image = ok ? std::move(image) : library::Image();
            load.moving = false;
            load.made = wanted;
            load.ready = true;
        }
        load.cancel = false; // a still picture always comes whole
        load.busy = false;
    };
    // On a PC the tour runs faster than the clock: load on the spot there, so
    // pictures and tests see the same thing every time (every frame of a
    // moving picture queued at once: a PC's memory has room).
    if (bounded)
        load.worker = std::thread(work);
    else
        work();
}

void Shell::load_backdrop()
{
    // As large as the design shows it (Context::backdrop_size): one that is
    // to be larger is read again. The player's own picture is shown whole,
    // so it keeps the screen's size.
    load_picture(backdrop_, context_.backdrop_path, context_.backdrop_size, context_.backdrop_size,
                 false);
    load_picture(wallpaper_, context_.wallpaper_path, context_.wallpaper_version, 1920, true);
}

void Shell::update(const InputFrame &input, float dt)
{
    feedback_.clear();
    if (concepts_.empty())
        return;
    if (!welcomed_)
    {
        welcomed_ = true;
        feedback_.play(audio::Cue::welcome);
    }

    // The switch and the info panel are for a gallery of designs. An app of
    // one has L1, R1 and the touchpad for itself.
    const int count = static_cast<int>(concepts_.size());
    const bool gallery = count > 1;
    if (gallery && (input.is_pressed(Action::page_next) || input.is_pressed(Action::page_prev)))
    {
        direction_ = input.is_pressed(Action::page_next) ? 1 : -1;
        show(static_cast<std::size_t>((static_cast<int>(current_) + direction_ + count) % count),
             true);
        feedback_.play(audio::Cue::tab, 1.0f, direction_ > 0 ? 0.3f : -0.3f);
    }
    if (gallery && input.is_pressed(Action::touch))
    {
        info_open_ = !info_open_;
        feedback_.play(info_open_ ? audio::Cue::modal_open : audio::Cue::modal_close);
    }
    else if (info_open_ && input.is_pressed(Action::back))
    {
        info_open_ = false;
        feedback_.play(audio::Cue::modal_close);
    }

    // The active design sees everything the shell does not use; nothing at
    // all while the info panel covers it.
    const std::uint32_t taken = gallery ? kShellActions : 0;
    InputFrame forwarded = input;
    forwarded.pressed &= ~taken;
    forwarded.released &= ~taken;
    forwarded.held &= ~taken;
    if (info_open_)
    {
        forwarded = InputFrame{};
        forwarded.connected = input.connected;
    }
    concepts_[current_]->update(forwarded, dt, feedback_);
    load_backdrop();
    // A moving background holds its first frame for reduced motion.
    wallpaper_.clock.advance(settings_.reduced_motion ? 0.0f : dt);

    if (context_.settings_changed)
    {
        context_.settings_changed = false;
        settings_changed_ = true;
        save_delay_ = 0.75f; // sliders change every frame: save once they rest
    }
    if (save_delay_ > 0.0f)
    {
        save_delay_ -= dt;
        if (save_delay_ <= 0.0f)
            save_settings();
    }

    transition_.update(dt);
    banner_ = std::max(0.0f, banner_ - dt);
    banner_show_.target = banner_ > 0.0f && !info_open_ ? 1.0f : 0.0f;
    banner_show_.update(dt, 10.0f);
    info_show_.target = info_open_ ? 1.0f : 0.0f;
    info_show_.update(dt, settings_.reduced_motion ? 40.0f : 14.0f);
    telemetry_.uptime += static_cast<double>(dt);
}

void Shell::record(Frame &frame, const Concept &design, float opacity, float dx, float scale)
{
    frame.reset();
    frame.glass_texture = glass_texture_;
    if (opacity < 1.0f || dx != 0.0f || scale != 1.0f)
    {
        for (gfx::DrawList *list : {&frame.scene, &frame.overlay})
        {
            list->push_opacity(opacity);
            list->push_transform(scale, gfx::kVirtualWidth * 0.5f, gfx::kVirtualHeight * 0.5f, dx,
                                 0.0f);
        }
    }
    design.draw(frame);
}

void Shell::rehearse()
{
    if (!concepts_.empty())
        record(frames_[0], *concepts_[current_], 1.0f, 0.0f, 1.0f);
}

void Shell::draw_chrome()
{
    const ConceptInfo &info = concepts_[current_]->info();
    const ui::GlyphStyle glyphs = ui::GlyphStyle::dark();
    const Color white = Color::rgb(0xffffff);
    char text[96];

    // ---- switcher banner: "L1  03 / 12  Name  R1", then the tagline ----
    const float banner = banner_show_.value;
    if (banner > 0.01f)
    {
        std::snprintf(text, sizeof(text), "%02zu / %02zu", current_ + 1, concepts_.size());
        const float count_w = fonts_.mono.measure(text, 22);
        const float name_w = fonts_.semibold.measure(info.name, 28);
        const float l1 = ui::button_width(ui::Button::l1, 36);
        const float width = 28 + l1 + 22 + count_w + 20 + name_w + 22 + l1 + 28;
        const float x = 960 - width * 0.5f;
        const float y = 34 - 30 * (1.0f - banner);
        chrome_.push_opacity(banner);
        chrome_.shadow({x, y + 10, width, 64}, 32, 30, Color::rgb(0x000000, 0.45f));
        chrome_.bordered_rect({x, y, width, 64}, 32, Color::rgb(0x0b0d16, 0.88f), 1.5f,
                              info.accent.with_alpha(0.55f));
        float cursor = x + 28;
        ui::draw_button(chrome_, fonts_, glyphs, ui::Button::l1, cursor, y + 32, 36);
        cursor += l1 + 22;
        ui::text(chrome_, fonts_.mono, text, cursor, y + 40, 22, white.with_alpha(0.6f));
        cursor += count_w + 20;
        ui::text(chrome_, fonts_.semibold, info.name, cursor, y + 42, 28, white);
        cursor += name_w + 22;
        ui::draw_button(chrome_, fonts_, glyphs, ui::Button::r1, cursor, y + 32, 36);
        const float tag_w = fonts_.regular.measure(info.tagline, 20) + 40;
        chrome_.rounded_rect({960 - tag_w * 0.5f, y + 74, tag_w, 36}, 18,
                             Color::rgb(0x0b0d16, 0.7f));
        ui::text(chrome_, fonts_.regular, info.tagline, 960, y + 99, 20, white.with_alpha(0.82f),
                 gfx::Align::center);
        chrome_.pop_opacity();
    }

    // ---- info panel: a frosted drawer on the right ----
    const float show = info_show_.value;
    if (show > 0.01f)
    {
        constexpr float kWidth = 660.0f;
        const float x = gfx::kVirtualWidth - kWidth * tween::clamp01(show) + 40.0f * (1.0f - show);
        chrome_.rounded_rect({0, 0, gfx::kVirtualWidth, gfx::kVirtualHeight}, 0,
                             Color::rgb(0x000000, 0.35f * show));
        chrome_.push_opacity(tween::clamp01(show));
        const gfx::Rect panel{x, 0, kWidth + 40, gfx::kVirtualHeight};
        chrome_.glass(glass_texture_, panel, 0, white);
        chrome_.rounded_rect(panel, 0, Color::rgb(0x0a0c14, 0.72f));
        chrome_.line(x, 0, x, gfx::kVirtualHeight, 2, info.accent.with_alpha(0.7f));

        const float left = x + 56;
        float y = 110;
        std::snprintf(text, sizeof(text), "DESIGN %02zu OF %02zu", current_ + 1, concepts_.size());
        ui::text(chrome_, fonts_.semibold, text, left, y, 18, info.accent, gfx::Align::left, 3.0f);
        y += 62;
        ui::text(chrome_, fonts_.display, info.name, left, y, 46, white);
        y += 20;
        for (const std::string &line : fonts_.regular.font->wrap(info.tagline, 24, kWidth - 112))
        {
            y += 34;
            ui::text(chrome_, fonts_.regular, line, left, y, 24, white.with_alpha(0.75f));
        }
        // From here on it ends over the version, however much there is to say:
        // a long list's lines stand closer.
        constexpr float kVersionLine = 952.0f;
        std::vector<std::vector<std::string>> shown;
        float tall = 70 + 14 + 70 + 40 + 34;
        for (const char *technique : info.techniques)
        {
            shown.push_back(fonts_.regular.font->wrap(technique, 22, kWidth - 150));
            tall += 10 + 30 * static_cast<float>(shown.back().size());
        }
        const float step = std::min(1.0f, (kVersionLine - 28 - y) / tall);
        y += 70 * step;
        ui::text(chrome_, fonts_.semibold, "WHAT IT SHOWS", left, y, 18, white.with_alpha(0.55f),
                 gfx::Align::left, 3.0f);
        y += 14 * step;
        for (const std::vector<std::string> &lines : shown)
        {
            bool first = true;
            for (const std::string &line : lines)
            {
                y += (first ? 40 : 30) * step;
                if (first)
                    chrome_.circle(left + 6, y - 8, 4, info.accent);
                first = false;
                ui::text(chrome_, fonts_.regular, line, left + 28, y, 22, white.with_alpha(0.9f));
            }
        }
        y += 70 * step;
        ui::text(chrome_, fonts_.semibold, "SOURCE", left, y, 18, white.with_alpha(0.55f),
                 gfx::Align::left, 3.0f);
        y += 40 * step;
        ui::text(chrome_, fonts_.mono, info.source, left, y, 21, white.with_alpha(0.9f));
        y += 34 * step;
        std::snprintf(text, sizeof(text), "sound set: %s", audio::sound_set_name(info.sounds));
        ui::text(chrome_, fonts_.mono, text, left, y, 21, white.with_alpha(0.6f));

        const ui::Hint hints[] = {
            {ui::Button::l1, "Switch design", ui::Button::r1},
            {ui::Button::touchpad, "Close"},
        };
        ui::HintLayout layout;
        layout.size = 34;
        layout.text_size = 22;
        // A single design has nothing to switch to.
        const bool several = concepts_.size() > 1;
        ui::draw_hints(chrome_, fonts_, glyphs, several ? hints : hints + 1, several ? 2 : 1, left,
                       false, layout);
        if (!context_.version.empty())
        {
            std::snprintf(text, sizeof(text), "ORION Media Center %s", context_.version.c_str());
            ui::text(chrome_, fonts_.regular, text, left, kVersionLine, 18, white.with_alpha(0.4f));
        }
        chrome_.pop_opacity();
    }

    if (settings_.show_fps && telemetry_.fps > 0.0f)
    {
        std::snprintf(text, sizeof(text), "%3.0f FPS  %4.1f ms  %zu draws  %zu shapes",
                      static_cast<double>(telemetry_.fps),
                      static_cast<double>(telemetry_.average_ms), telemetry_.draw_calls,
                      telemetry_.instances);
        const float w = fonts_.mono.measure(text, 18) + 28;
        chrome_.rounded_rect({20, 1036, w, 30}, 8, Color::rgb(0x000000, 0.55f));
        ui::text(chrome_, fonts_.mono, text, 34, 1058, 18, white.with_alpha(0.9f));
    }
}

} // namespace hui::app
