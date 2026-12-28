// ORION Media Center - Activity: every install and download running, with its progress.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/activity_panel.hpp"

#include "core/i18n.hpp"
#include "ui/components/action_glyph.hpp"
#include "ui/components/component.hpp"
#include "ui/components/overlay.hpp"
#include "ui/components/progress.hpp"
#include "ui/glyphs.hpp"
#include "ui/widgets.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace hui::orion
{

namespace
{

constexpr float kHintSize = 34.0f;
constexpr float kHintRoom = 62.0f; // under the jobs, for the hint
constexpr float kRow = 116.0f;     // the name, the bar, and the speed under it
constexpr float kBarRow = 84.0f;   // the name and the bar
constexpr float kLine = 56.0f;     // waiting or finished: the name and a word
constexpr float kNextLine = 30.0f; // each line more of that
constexpr int kMostLines = 3;
constexpr float kText = 26.0f;
constexpr float kDetail = 22.0f;

// Under this, an average says more about the start than the speed.
constexpr double kFirstSeconds = 3.0;

// What became of a job that does not run.
std::string word_of(ActivityState state)
{
    if (state == ActivityState::waiting)
        return i18n::tr("Waiting");
    return state == ActivityState::done ? i18n::tr("Done") : i18n::tr("Failed");
}

} // namespace

std::string transfer_speed(std::uint64_t done, std::uint64_t total, double seconds)
{
    if (seconds < kFirstSeconds || done == 0)
        return {};
    const double per_second = static_cast<double>(done) / seconds;
    char speed[32];
    std::snprintf(speed, sizeof(speed), "%.1f", per_second / 1e6);
    std::string text = i18n::trf("{0} MB/s", {speed});
    if (total <= done)
        return text;
    const auto minutes =
        static_cast<long long>(std::ceil(static_cast<double>(total - done) / per_second / 60.0));
    text += "  ·  ";
    if (minutes <= 1)
        return text + i18n::tr("about a minute left");
    if (minutes < 60)
        return text + i18n::trf("about {0} min left", {std::to_string(minutes)});
    return text + i18n::trf("about {0} h {1} min left",
                            {std::to_string(minutes / 60), std::to_string(minutes % 60)});
}

std::string megabytes(std::uint64_t bytes)
{
    return std::to_string((bytes + 500'000u) / 1'000'000u) + " MB";
}

std::string size_text(std::uint64_t bytes)
{
    constexpr std::uint64_t kGb = 1'000'000'000u;
    if (bytes < kGb)
        return megabytes(bytes);
    char text[32];
    std::snprintf(text, sizeof(text), "%.1f GB",
                  static_cast<double>(bytes) / static_cast<double>(kGb));
    return text;
}

std::string moving_art_text(int done, int total)
{
    if (total <= 0)
        return i18n::tr("Copying box art…");
    return i18n::trf("Copying box art  ·  {0} of {1}",
                     {std::to_string(std::min(done, total)), std::to_string(total)});
}

std::vector<ActivityJob> activity_jobs(const ActivityNow &now)
{
    using i18n::tr;
    using i18n::trf;
    std::vector<ActivityJob> out;
    const auto add = [&out](std::string text, float progress = -1.0f)
    {
        ActivityJob job;
        job.text = std::move(text);
        job.progress = progress;
        out.push_back(std::move(job));
    };
    if (now.installing)
    {
        // A 7z is read in more than one pass: never more than all of it.
        const std::uint64_t total = now.install_total;
        const std::uint64_t done = total > 0 ? std::min(now.install_done, total) : now.install_done;
        add(total > 0 ? trf("Installing {0}  ·  {1} of {2}",
                            {now.install_name, size_text(done), size_text(total)})
                      : trf("Installing {0}…", {now.install_name}),
            total > 0 ? std::min(1.0f, static_cast<float>(done) / static_cast<float>(total))
                      : -1.0f);
        out.back().name = now.install_name;
        out.back().detail = transfer_speed(done, total, now.install_seconds);
    }
    if (now.sending)
    {
        const std::uint64_t size = now.package_size;
        const std::uint64_t sent = std::min(now.package_sent, size);
        add(trf("Sending {0} to the console's installer  ·  {1} of {2}",
                {now.package_name, size_text(sent), size_text(size)}),
            size > 0 ? static_cast<float>(sent) / static_cast<float>(size) : -1.0f);
        out.back().name = now.package_name;
        if (!now.package_trouble.empty())
        {
            out.back().detail = trf("Network drive: {0}", {now.package_trouble});
            out.back().names = now.package_trouble;
        }
    }
    if (now.uninstalling)
    {
        add(trf("Asking the console to uninstall {0}…", {now.uninstall_name}));
        out.back().name = now.uninstall_name;
    }
    if (!now.deleting.empty())
    {
        add(trf("Deleting {0}…", {now.deleting.front()}));
        out.back().name = now.deleting.front();
    }
    if (now.fetching)
    {
        add(fetching_text(now.fetch, now.fetch_name, megabytes(now.fetched)));
        out.back().name = now.fetch_name;
        out.back().fetch = true;
    }
    if (now.updating && now.unpacking)
        add(trf("Checking and unpacking ORION {0}…", {now.update_version}));
    else if (now.updating)
    {
        // The file as it grows, against the size GitHub lists.
        add(now.update_size > 0
                ? trf("Downloading ORION {0}  ·  {1} of {2}",
                      {now.update_version, megabytes(now.update_done), megabytes(now.update_size)})
                : trf("Downloading ORION {0}  ·  {1}",
                      {now.update_version, megabytes(now.update_done)}),
            now.update_size > 0
                ? static_cast<float>(now.update_done) / static_cast<float>(now.update_size)
                : -1.0f);
    }
    if (now.art)
    {
        // The game looked for now, and under the bar the next few. Of every
        // game the run looks at: a game asked only its case's back or its
        // disc's picture is counted like the rest.
        const std::vector<std::string> &waiting = now.art_waiting;
        add(waiting.empty()
                ? trf("Downloading box art  ·  {0} of {1}",
                      {std::to_string(now.art_done), std::to_string(now.art_jobs)})
                : trf("Downloading box art for {0}  ·  {1} of {2}",
                      {waiting.front(), std::to_string(std::min(now.art_done + 1, now.art_jobs)),
                       std::to_string(now.art_jobs)}),
            now.art_jobs > 0 ? static_cast<float>(now.art_done) / static_cast<float>(now.art_jobs)
                             : -1.0f);
        if (!waiting.empty())
            out.back().name = waiting.front();
        if (waiting.size() > 1)
        {
            std::string next = waiting[1];
            for (std::size_t i = 2; i < waiting.size(); ++i)
                next += ", " + waiting[i];
            const int more = now.art_jobs - now.art_done - static_cast<int>(waiting.size());
            out.back().detail = more > 0
                                    ? trf("Next: {0} and {1} more", {next, std::to_string(more)})
                                    : trf("Next: {0}", {next});
            out.back().names = std::move(next);
        }
    }
    if (now.moving_art)
        add(moving_art_text(now.art_moved, now.art_to_move),
            now.art_to_move > 0 ? std::min(1.0f, static_cast<float>(now.art_moved) /
                                                     static_cast<float>(now.art_to_move))
                                : -1.0f);
    if (now.romm_listing)
    {
        add(now.romm_total > 0
                ? trf("Listing RomM's games  ·  {0} of {1}",
                      {std::to_string(now.romm_games), std::to_string(now.romm_total)})
                : tr("Asking RomM for its games…"),
            now.romm_total > 0 ? std::min(1.0f, static_cast<float>(now.romm_games) /
                                                    static_cast<float>(now.romm_total))
                               : -1.0f);
    }
    if (now.scanning)
        add(tr("Looking for emulators and their games…"));
    if (now.backgrounds)
        add(tr("Copying game backgrounds…"));
    if (now.pictures)
        add(tr("Copying HD pictures…"));
    // Then what waits its turn, then what ended, the latest first.
    for (std::size_t i = 1; i < now.deleting.size(); ++i)
    {
        add(trf("Delete {0}", {now.deleting[i]}));
        out.back().state = ActivityState::waiting;
    }
    for (const std::string &name : now.apps_waiting)
    {
        add(trf("Uninstall {0}", {name}));
        out.back().state = ActivityState::waiting;
    }
    for (const std::string &path : now.packages_waiting)
    {
        add(trf("Install {0}", {path}));
        out.back().state = ActivityState::waiting;
    }
    for (const std::string &name : now.romm_waiting)
    {
        add(trf("Download {0} from RomM", {name}));
        out.back().state = ActivityState::waiting;
    }
    out.insert(out.end(), now.finished.begin(), now.finished.end());
    return out;
}

ActivityPanel::ActivityPanel()
{
    sheet_.style.edge = ui::SheetEdge::center;
    sheet_.style.size = 1280.0f;
    sheet_.style.height = 720.0f;
    sheet_.style.padding = 48.0f;
    sheet_.style.title_size = 42.0f;
    sheet_.set_title(i18n::tr("Activity"));
    sheet_.content = [this](ui::Canvas &canvas, const gfx::Rect &area, float)
    { draw_content(canvas, area); };
}

void ActivityPanel::set_theme(const ui::Theme &theme, bool reduced_motion)
{
    sheet_.style.theme = theme;
    sheet_.style.reduced_motion = reduced_motion;
    reduced_motion_ = reduced_motion;
}

void ActivityPanel::open(ui::Feedback &feedback)
{
    sheet_.set_title(i18n::tr("Activity")); // in the language chosen now
    sheet_.open(feedback);
}

void ActivityPanel::close(ui::Feedback &feedback)
{
    sheet_.close(feedback);
}

bool ActivityPanel::has_finished() const
{
    return std::any_of(
        jobs_.begin(), jobs_.end(), [](const ActivityJob &job)
        { return job.state == ActivityState::done || job.state == ActivityState::failed; });
}

float ActivityPanel::row_height(std::size_t row) const
{
    const ActivityJob &job = jobs_[row];
    if (job.state == ActivityState::running)
        return job.detail.empty() ? kBarRow : kRow;
    const int lines = row < row_lines_.size() ? row_lines_[row] : 1;
    return kLine + kNextLine * static_cast<float>(lines - 1);
}

int ActivityPanel::last_first() const
{
    float below = 0.0f;
    int first = static_cast<int>(jobs_.size());
    while (first > 0 &&
           below + row_height(static_cast<std::size_t>(first - 1)) <= rows_height_ + 0.5f)
    {
        --first;
        below += row_height(static_cast<std::size_t>(first));
    }
    return first;
}

bool ActivityPanel::handle(const InputFrame &input, ui::Feedback &feedback)
{
    if (!sheet_.is_open())
        return false;
    if (input.is_pressed(Action::l3))
        return true;
    if (input.is_pressed(Action::west))
    {
        if (!has_finished())
            ui::refuse(feedback, sheet_.style, input, pulse_);
        else
        {
            clear_asked_ = true;
            ui::play_cue(feedback, sheet_.style, audio::Cue::erase);
        }
        return false;
    }
    if (input.nav == Direction::up || input.nav == Direction::down)
    {
        const int to = std::clamp(first_ + (input.nav == Direction::down ? 1 : -1), 0,
                                  std::max(0, last_first()));
        if (to == first_)
            ui::refuse(feedback, sheet_.style, input, pulse_);
        else
        {
            first_ = to;
            ui::play_cue(feedback, sheet_.style, audio::Cue::focus);
        }
        return false;
    }
    return sheet_.handle(input, feedback) == ui::Event::cancelled;
}

void ActivityPanel::update(float dt)
{
    clock_ += dt;
    // Jobs end and finished ones are cleared: the top row stays in the list.
    first_ = std::clamp(first_, 0, std::max(0, last_first()));
    pulse_.update(dt, 9.0f);
    sheet_.update(dt);
}

void ActivityPanel::draw(ui::Canvas &canvas) const
{
    sheet_.draw(canvas);
}

void ActivityPanel::draw_content(ui::Canvas &canvas, const gfx::Rect &area) const
{
    const ui::Theme &theme = sheet_.style.theme;
    ui::Painter paint(canvas.list, canvas.fonts, theme, canvas.glass);
    if (jobs_.empty())
        paint.body(i18n::tr("Nothing is installing or downloading"), area.x, area.y + 40.0f, kText,
                   theme.text_muted);
    rows_height_ = area.h - kHintRoom;
    const auto measured = [&paint](float size)
    { return [&paint, size](std::string_view text) { return paint.body_width(text, size); }; };
    // What waits or has ended is read whole: a line, or the few it takes,
    // beside the word at the right that says which of the three it is.
    float word_room = 0.0f;
    for (const ActivityState state :
         {ActivityState::waiting, ActivityState::done, ActivityState::failed})
        word_room = std::max(word_room, paint.label_width(word_of(state), kDetail));
    const float ended_room = area.w - word_room - 32.0f;
    const auto ended = [&](const ActivityJob &job)
    {
        if (paint.body_width(job.text, kDetail) <= ended_room)
            return std::vector<std::string>{job.text};
        return ui::wrap_body(paint, job.text, kDetail, ended_room, kMostLines);
    };
    row_lines_.assign(jobs_.size(), 1);
    for (std::size_t i = 0; i < jobs_.size(); ++i)
    {
        if (jobs_[i].state != ActivityState::running)
            row_lines_[i] = std::max(1, static_cast<int>(ended(jobs_[i]).size()));
    }
    // A refused scroll nudges the rows, as a list does at its ends.
    const float nudge =
        reduced_motion_ ? 0.0f : std::sin(pulse_.value * 18.0f) * 8.0f * pulse_.value;
    const float bottom = area.y + rows_height_ + 0.5f;
    float top = area.y;
    int last = first_ - 1;
    for (int i = first_; i < static_cast<int>(jobs_.size()); ++i)
    {
        const ActivityJob &job = jobs_[static_cast<std::size_t>(i)];
        const float height = row_height(static_cast<std::size_t>(i));
        if (top + height > bottom)
            break;
        last = i;
        const float y = top + nudge;
        top += height;
        if (job.state != ActivityState::running)
        {
            // The name, and at the right what became of it.
            const bool waiting = job.state == ActivityState::waiting;
            const std::string word = word_of(job.state);
            const gfx::Color done = ui::readable(theme.accent, ui::solid_surface(theme));
            const gfx::Color tone = waiting                            ? theme.text_muted
                                    : job.state == ActivityState::done ? done
                                                                       : theme.text;
            float baseline = y + 34.0f;
            paint.label(word, area.x + area.w - paint.label_width(word, kDetail), baseline, kDetail,
                        tone);
            for (const std::string &line : ended(job))
            {
                paint.body(line, area.x, baseline, kDetail,
                           waiting ? theme.text_muted : theme.text);
                baseline += kNextLine;
            }
            continue;
        }
        // One line, whatever the game is called: how far it is stays.
        paint.body(ui::fit_part(job.text, job.name, area.w, measured(kText), ui::fit_name), area.x,
                   y + 34.0f, kText, theme.text);
        const gfx::Rect track{area.x, y + 54.0f, area.w, 10.0f};
        if (job.progress >= 0.0f)
            paint.progress(track, std::clamp(job.progress, 0.0f, 1.0f));
        else
        {
            // The end is not known: a stretch of the bar that sweeps across.
            canvas.list.rounded_rect(track, track.h * 0.5f, theme.text.with_alpha(0.12f));
            const float span = track.w * 0.25f;
            const float sweep = reduced_motion_ ? 0.375f : std::fmod(clock_ * 0.45f, 1.0f);
            const float x = track.x + (track.w - span) * sweep;
            canvas.list.rounded_rect({x, track.y, span, track.h}, track.h * 0.5f, theme.accent);
        }
        if (!job.detail.empty())
            paint.body(ui::fit_part(job.detail, job.names, area.w, measured(kDetail)), area.x,
                       y + 92.0f, kDetail, theme.text_muted);
    }
    // The foot: which rows show when not all fit, Square to clear the
    // finished ones, Circle to close.
    const float size = 24.0f;
    const float cy = area.y + area.h - kHintSize * 0.5f;
    const int count = static_cast<int>(jobs_.size());
    if (count > 0 && (first_ > 0 || last < count - 1))
        paint.label(i18n::trf("{0}–{1} of {2}", {std::to_string(first_ + 1),
                                                 std::to_string(last + 1), std::to_string(count)}),
                    area.x, cy + size * 0.36f, size, theme.text_muted);
    float right = area.x + area.w;
    const auto hint = [&](Action action, const std::string &label)
    {
        const float label_w = paint.label_width(label, size);
        const float glyph_w = ui::action_glyph_width(action, kHintSize);
        ui::draw_action_glyph(canvas, theme, action, right - label_w - 12.0f - glyph_w, cy,
                              kHintSize);
        paint.label(label, right - label_w, cy + size * 0.36f, size, theme.text);
        right -= label_w + 12.0f + glyph_w + 36.0f;
    };
    hint(Action::back, i18n::tr("Close"));
    if (has_finished())
        hint(Action::west, i18n::tr("Clear finished"));
}

} // namespace hui::orion
