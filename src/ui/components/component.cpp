// ORION Media Center - Components: shared helpers and the gliding focus highlight.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ui/components/component.hpp"

#include <algorithm>
#include <cmath>

namespace hui::ui
{

using gfx::Color;
using gfx::Rect;

const Theme &default_theme()
{
    return themes()[0];
}

void play_cue(Feedback &feedback, const ComponentStyle &style, audio::Cue cue, float x, float pitch,
              float gain)
{
    if (cue == audio::Cue::count)
        return;
    audio::CueEvent event;
    event.cue = cue;
    event.pitch = pitch;
    event.pan = style.sounds.pan && x >= 0.0f ? pan_for_x(x) : 0.0f;
    event.gain = gain * style.sounds.gain;
    event.set = style.sounds.set;
    feedback.cues.push_back(event);
}

Event refuse(Feedback &feedback, const ComponentStyle &style, const InputFrame &input, Pulse &pulse,
             float x)
{
    if (input.nav_repeat)
        return Event::refused;
    play_cue(feedback, style, style.sounds.refuse, x, 1.0f, 0.6f);
    if (style.sounds.rumble > 0.0f)
        feedback.rumble(0.25f * style.sounds.rumble, 0.05f);
    if (!style.reduced_motion)
        pulse.trigger();
    return Event::refused;
}

namespace
{

constexpr float kLeastShare = 0.75f; // of its size, how small a text too long is drawn ...
constexpr float kLeastSize = 15.0f;  // ... and never under this
constexpr int kSizeSteps = 6;        // from the one to the other

float size_for(float size, float width, const std::function<float(float)> &measure)
{
    const float least = std::min(size, std::max(size * kLeastShare, kLeastSize));
    for (int step = 0; step < kSizeSteps; ++step)
    {
        const float at = size + (least - size) * static_cast<float>(step) / kSizeSteps;
        if (measure(at) <= width)
            return at;
    }
    return least;
}

// Where the characters of a text begin, whole UTF-8 ones.
std::vector<std::size_t> characters_of(std::string_view text)
{
    std::vector<std::size_t> starts;
    for (std::size_t at = 0; at < text.size(); ++at)
    {
        if ((static_cast<unsigned char>(text[at]) & 0xc0) != 0x80)
            starts.push_back(at);
    }
    return starts;
}

// Where the brackets a name ends in begin, each with the space before it:
// all of them first ("Moor Lane| (Europe) (Rev 1)"), then one group less, to
// the last alone. Nothing for a name that ends in none, or is nothing else.
std::vector<std::size_t> endings_of(std::string_view name)
{
    std::vector<std::size_t> endings;
    while (!name.empty() && (name.back() == ')' || name.back() == ']'))
    {
        const char close = name.back();
        const char open = close == ')' ? '(' : '[';
        std::size_t at = name.size();
        int within = 0; // "(Disc 2 (Bonus))"
        do
        {
            --at;
            within += name[at] == close ? 1 : name[at] == open ? -1 : 0;
        } while (within > 0 && at > 0);
        if (within > 0 || at == 0 || name[at - 1] != ' ')
            break;
        name = name.substr(0, at - 1);
        while (!name.empty() && name.back() == ' ')
            name.remove_suffix(1);
        if (name.empty())
            break;
        endings.insert(endings.begin(), at - 1);
    }
    return endings;
}

// A name with its middle left out: up to byte `end`, "...", and from byte
// `rest` on.
std::string without_middle(std::string_view name, std::size_t end, std::size_t rest)
{
    std::string cut(name.substr(0, end));
    while (!cut.empty() && (cut.back() == ' ' || cut.back() == '(' || cut.back() == '['))
        cut.pop_back();
    cut += "...";
    cut += name.substr(rest);
    return cut;
}

// A name as long as `fits` allows with the brackets it ends in behind it. A
// word of it has to stay, and half as many letters as they have: brackets
// alone say as little as a name without them. Empty where that does not fit.
std::string keeping_brackets(std::string_view name,
                             const std::function<bool(std::string_view)> &fits)
{
    const std::vector<std::size_t> endings = endings_of(name);
    if (endings.empty())
        return {};
    const std::vector<std::size_t> starts = characters_of(name);
    for (const std::size_t rest : endings)
    {
        const auto with = [&](std::size_t characters)
        { return without_middle(name, starts[characters], rest); };
        std::size_t too_many = static_cast<std::size_t>(
            std::lower_bound(starts.begin(), starts.end(), rest) - starts.begin());
        // (`rest` is the space before them.)
        std::size_t most = std::max<std::size_t>((starts.size() - too_many - 1) / 2, 4);
        if (too_many <= most || !fits(with(most)))
            continue;
        while (too_many - most > 1)
        {
            const std::size_t middle = most + (too_many - most) / 2;
            (fits(with(middle)) ? most : too_many) = middle;
        }
        return with(most);
    }
    return {};
}

// A place made as wide as its text comes out a hair narrower once what is
// round the text has been taken off it again: a button of its own width cut
// the end of its label.
bool goes_in(std::string_view text, float width,
             const std::function<float(std::string_view)> &measure)
{
    constexpr float kRounding = 0.1f;
    return measure(text) <= width + kRounding;
}

} // namespace

std::string fit_text(std::string_view text, float width,
                     const std::function<float(std::string_view)> &measure)
{
    if (goes_in(text, width, measure))
        return std::string(text);
    std::string cut(text);
    while (!cut.empty())
    {
        // A whole character: its continuation bytes (10xxxxxx), then the
        // byte that starts it. Stopping at the continuation bytes alone left
        // half an "ü" behind, drawn as a "?".
        while (!cut.empty() && (static_cast<unsigned char>(cut.back()) & 0xc0) == 0x80)
            cut.pop_back();
        if (!cut.empty())
            cut.pop_back();
        while (!cut.empty() && cut.back() == ' ')
            cut.pop_back();
        if (measure(cut + "...") <= width)
            break;
    }
    return cut + "...";
}

std::string fit_end(std::string_view text, float width,
                    const std::function<float(std::string_view)> &measure)
{
    if (goes_in(text, width, measure))
        return std::string(text);
    std::string cut;
    while (!text.empty())
    {
        // A whole character: its lead, then the bytes that continue it.
        text.remove_prefix(1);
        while (!text.empty() && (static_cast<unsigned char>(text.front()) & 0xc0) == 0x80)
            text.remove_prefix(1);
        cut = "...";
        cut += text;
        if (measure(cut) <= width)
            break;
    }
    return cut;
}

std::string fit_middle(std::string_view text, float width,
                       const std::function<float(std::string_view)> &measure)
{
    if (goes_in(text, width, measure))
        return std::string(text);
    const std::vector<std::size_t> starts = characters_of(text);
    // One character less at a time, by turns off the first half and the last.
    for (std::size_t kept = starts.size(); kept-- > 1;)
    {
        const std::size_t head = kept / 2;
        std::string cut(text.substr(0, starts[head]));
        while (!cut.empty() && cut.back() == ' ')
            cut.pop_back();
        cut += "...";
        cut += text.substr(starts[starts.size() - (kept - head)]);
        if (measure(cut) <= width)
            return cut;
    }
    return "...";
}

std::string fit_name(std::string_view name, float width,
                     const std::function<float(std::string_view)> &measure)
{
    if (goes_in(name, width, measure))
        return std::string(name);
    std::string cut =
        keeping_brackets(name, [&](std::string_view s) { return measure(s) <= width; });
    return cut.empty() ? fit_text(name, width, measure) : cut;
}

std::string fit_part(std::string_view text, std::string_view part, float width,
                     const std::function<float(std::string_view)> &measure, TextCut cut)
{
    if (goes_in(text, width, measure))
        return std::string(text);
    const std::size_t at = part.empty() ? std::string_view::npos : text.find(part);
    if (at == std::string_view::npos)
        return fit_text(text, width, measure);
    const std::string_view before = text.substr(0, at);
    const std::string_view after = text.substr(at + part.size());
    const std::string name = cut(part, width - measure(before) - measure(after), measure);
    if (name == "...")
        return fit_text(text, width, measure);
    std::string whole(before);
    whole += name;
    whole += after;
    return fit_text(whole, width, measure);
}

std::string shorten_part(std::string_view text, std::string_view part, float most,
                         const std::function<float(std::string_view)> &measure)
{
    const std::size_t at = part.empty() ? std::string_view::npos : text.find(part);
    if (at == std::string_view::npos || measure(text) <= most)
        return std::string(text);
    const auto around = [&](std::string_view name)
    {
        std::string whole(text.substr(0, at));
        whole += name;
        whole += text.substr(at + part.size());
        return whole;
    };
    if (const std::string kept = keeping_brackets(part, [&](std::string_view name)
                                                  { return measure(around(name)) <= most; });
        !kept.empty())
        return around(kept);
    const std::vector<std::size_t> starts = characters_of(part);
    const auto with = [&](std::size_t characters)
    { return around(without_middle(part, starts[characters], part.size())); };
    // Halved, not letter by letter: a file's name can be two hundred long,
    // and every try wraps the text anew.
    std::size_t fits = 0;
    std::size_t end = starts.size();
    while (end - fits > 1)
    {
        const std::size_t middle = fits + (end - fits) / 2;
        (measure(with(middle)) <= most ? fits : end) = middle;
    }
    return with(fits);
}

ParagraphLines name_lines(const FontRef &font, std::string_view name, float size, float width,
                          int max_lines)
{
    ParagraphLines set = paragraph_lines(font, name, size, width, max_lines);
    if (!set.truncated)
        return set;
    const auto lines = [&](std::string_view text)
    { return static_cast<float>(font.font->wrap(text, size, width).size()); };
    const float most = static_cast<float>(std::max(max_lines, 1));
    set = paragraph_lines(font, shorten_part(name, name, most, lines), size, width, max_lines);
    set.truncated = true;
    return set;
}

std::string first_letters(std::string_view name, std::size_t count)
{
    std::size_t end = 0;
    for (std::size_t seen = 0; end < name.size() && seen < count; ++seen)
    {
        ++end;
        while (end < name.size() && (static_cast<unsigned char>(name[end]) & 0xc0) == 0x80)
            ++end;
    }
    return std::string(name.substr(0, end));
}

std::string fit_label(const Painter &paint, std::string_view text, float size, float width)
{
    return fit_text(text, width, [&](std::string_view s) { return paint.label_width(s, size); });
}

std::string fit_name(const Painter &paint, std::string_view name, float size, float width)
{
    return fit_name(name, width, [&](std::string_view s) { return paint.label_width(s, size); });
}

std::string fit_body(const Painter &paint, std::string_view text, float size, float width)
{
    return fit_text(text, width, [&](std::string_view s) { return paint.body_width(s, size); });
}

float label_size_for(const Painter &paint, std::string_view text, float size, float width)
{
    return size_for(size, width, [&](float at) { return paint.label_width(text, at); });
}

float body_size_for(const Painter &paint, std::string_view text, float size, float width)
{
    return size_for(size, width, [&](float at) { return paint.body_width(text, at); });
}

FittedText shrink_label(const Painter &paint, std::string_view text, float size, float width)
{
    const float at = label_size_for(paint, text, size, width);
    return {fit_label(paint, text, at, width), at};
}

FittedText shrink_body(const Painter &paint, std::string_view text, float size, float width)
{
    const float at = body_size_for(paint, text, size, width);
    return {fit_body(paint, text, at, width), at};
}

void Highlight::snap(const Rect &r)
{
    x_.snap(r.x);
    y_.snap(r.y);
    w_.snap(r.w);
    h_.snap(r.h);
}

void Highlight::target(const Rect &r)
{
    x_.target = r.x;
    y_.target = r.y;
    w_.target = r.w;
    h_.target = r.h;
}

void Highlight::update(float dt, const ComponentStyle &style)
{
    // A highlight must feel immediate whatever the theme's pace, and a hard
    // bounce on a focus ring reads as a glitch: both are clamped.
    const float omega = std::max(style.omega(), 18.0f);
    const float damping = std::max(style.damping(), 0.78f);
    x_.update(dt, omega, damping);
    y_.update(dt, omega, damping);
    w_.update(dt, omega, damping);
    h_.update(dt, omega, damping);
    refusal_.update(dt, 9.0f);
}

Rect Highlight::rect(float time) const
{
    return {x_.value + shake(refusal_.value, time, 10.0f), y_.value, w_.value, h_.value};
}

float Highlight::coverage(const Rect &item) const
{
    const float dx = std::fabs(x_.value - item.x) / std::max(item.w, 1.0f);
    const float dy = std::fabs(y_.value - item.y) / std::max(item.h, 1.0f);
    return tween::clamp01(1.0f - std::max(dx, dy));
}

Color Highlight::text_color(const ComponentStyle &style, const HighlightStyle &look, float focus)
{
    return text_color(style, look, focus, style.theme.text);
}

Color Highlight::text_color(const ComponentStyle &style, const HighlightStyle &look, float focus,
                            Color resting)
{
    if (look.kind != HighlightKind::fill)
        return resting;
    const Color plate = look.color.a > 0.0f ? look.color : style.theme.primary;
    const Color on = look.color.a > 0.0f ? Painter::on(plate) : style.theme.on_primary;
    return gfx::mix(resting, on, tween::clamp01(focus));
}

void Highlight::draw(Canvas &canvas, const ComponentStyle &style, const HighlightStyle &look,
                     float amount) const
{
    if (look.kind == HighlightKind::none || amount <= 0.001f)
        return;
    const Theme &theme = style.theme;
    const Rect r = rect(canvas.time).inset(-look.grow);
    Painter paint(canvas.list, canvas.fonts, theme, canvas.glass);
    const float radius = look.radius >= 0.0f ? std::min(look.radius, std::min(r.w, r.h) * 0.5f)
                                             : paint.control_radius(r);
    const float idle =
        look.breathe && !style.reduced_motion ? 0.82f + 0.18f * breathe(canvas.time) : 1.0f;
    const Color focus = look.color.a > 0.0f ? look.color : theme.focus;

    switch (look.kind)
    {
    case HighlightKind::ring:
        paint.focus_ring(r, radius, amount);
        break;
    case HighlightKind::fill:
    {
        const Color plate = look.color.a > 0.0f ? look.color : theme.primary;
        canvas.list.push_opacity(amount);
        paint.surface(r, radius, plate, theme.outline, 1.0f);
        canvas.list.pop_opacity();
        break;
    }
    case HighlightKind::tint:
        paint.fill(r, radius, focus.with_alpha(0.2f * amount * idle));
        paint.stroke(r, radius, std::max(theme.border, 1.5f), focus.with_alpha(0.75f * amount));
        break;
    case HighlightKind::bar:
        paint.fill(r, radius, focus.with_alpha(0.12f * amount));
        paint.fill({r.x, r.y + 8.0f, look.thickness, r.h - 16.0f},
                   theme.corner == Corner::round ? look.thickness * 0.5f : 0.0f,
                   focus.with_alpha(amount));
        break;
    case HighlightKind::underline:
        paint.fill({r.x, r.y + r.h - look.thickness, r.w, look.thickness},
                   theme.corner == Corner::round ? look.thickness * 0.5f : 0.0f,
                   focus.with_alpha(amount));
        break;
    case HighlightKind::glow:
        canvas.list.glow(r, radius, 26.0f, focus.with_alpha(0.5f * amount * idle));
        paint.fill(r, radius, gfx::mix(theme.surface, focus, 0.14f).with_alpha(amount));
        paint.stroke(r, radius, 2.0f, focus.with_alpha(amount));
        break;
    case HighlightKind::none:
        break;
    }
}

} // namespace hui::ui
