// ORION Media Center - Medium art: a game's disc, cartridge, card or disk as its system's is made.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/medium_art.hpp"

#include "ui/components/component.hpp"
#include "ui/theme.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <string>
#include <vector>

namespace hui::orion
{

namespace
{

using gfx::Color;
using gfx::Point;
using gfx::Rect;
using library::MediumKind;
using library::MediumShape;
using library::Moulding;

const Color kWhite = Color::rgb(0xffffff);
const Color kBlack = Color::rgb(0x000000);
const Color kSteel = Color::rgb(0xe3e7ee);
const Color kSteelDark = Color::rgb(0xaab0bb);
const Color kPaper = Color::rgb(0xf3f0e6);
const Color kHole = Color::rgb(0x0b0d12);

Color white(float alpha)
{
    return kWhite.with_alpha(alpha);
}
Color black(float alpha)
{
    return kBlack.with_alpha(alpha);
}

// The part of a picture that fills a frame of this shape (width over
// height): cut evenly at its sides, or more off its foot than its top, where
// the name is printed.
Rect filling(Rect uv, float picture, float frame, float from_top = 0.5f)
{
    if (picture > frame)
    {
        const float keep = frame / picture;
        uv.x += uv.w * (1.0f - keep) * 0.5f;
        uv.w *= keep;
    }
    else
    {
        const float keep = picture / frame;
        uv.y += uv.h * (1.0f - keep) * from_top;
        uv.h *= keep;
    }
    return uv;
}

// What a medium is drawn on: the rectangle it fills, measured in its own
// millimetres from its top left. Lying down, a millimetre is fewer pixels
// tall than wide.
struct Ground
{
    gfx::DrawList &list;
    const ui::Fonts &fonts;
    const MediumArt &art;
    Rect r;
    float across = 1.0f;    // pixels to a millimetre
    float down = 1.0f;      // the same, from top to foot
    float lettering = 1.0f; // 1 while it stands upright, 0 once it lies too flat to read

    const MediumShape &shape() const
    {
        return art.shape;
    }
    Color plastic() const
    {
        return Color::rgb(art.shape.plastic);
    }
    Rect mm(float x, float y, float w, float h) const
    {
        return {r.x + x * across, r.y + y * down, w * across, h * down};
    }
    // Fractions of the whole.
    Rect part(float x, float y, float w, float h) const
    {
        return {r.x + x * r.w, r.y + y * r.h, w * r.w, h * r.h};
    }
    Rect label() const
    {
        const MediumShape::Label &at = art.shape.label;
        return part(at.x, at.y, at.w, at.h);
    }
    // A rectangle with round corners (in millimetres).
    void fill(const Rect &a, float corner, Color top, Color bottom, std::uint32_t texture = 0,
              const Rect &uv = gfx::kFullUv) const
    {
        const Point corners[4] = {
            {a.x, a.y}, {a.x + a.w, a.y}, {a.x + a.w, a.y + a.h}, {a.x, a.y + a.h}};
        list.quad(texture, corners, uv, top, bottom,
                  {corner * across / std::max(a.w, 1.0f), corner * down / std::max(a.h, 1.0f)});
    }
    void flat(const Rect &a, Color colour) const
    {
        fill(a, 0.0f, colour, colour);
    }
    // A circle about a point, all in millimetres: an ellipse once it lies down.
    void round(float x, float y, float radius, Color top, Color bottom, std::uint32_t texture = 0,
               const Rect &uv = gfx::kFullUv) const
    {
        fill(mm(x - radius, y - radius, 2.0f * radius, 2.0f * radius), radius, top, bottom, texture,
             uv);
    }
    // Grooves across a rectangle, each with its lower edge lit.
    void ribs(const Rect &a, int count) const
    {
        const float step = a.h / static_cast<float>(count);
        const float thick = std::max(1.0f, step * 0.34f);
        for (int i = 0; i < count; ++i)
        {
            const float y = a.y + step * (static_cast<float>(i) + 0.33f);
            flat({a.x, y, a.w, thick}, black(0.3f));
            flat({a.x, y + thick, a.w, std::max(1.0f, thick * 0.5f)}, white(0.16f));
        }
    }
    // Words about a point, as large as they fit: smaller before they are cut.
    void words(const ui::FontRef &font, std::string_view text, float cx, float cy, float size,
               float width, int lines, Color colour, float tracking = 0.0f) const
    {
        if (lettering <= 0.0f || text.empty() || size < 4.0f)
            return;
        ui::ParagraphLines set = ui::paragraph_lines(font, text, size, width, lines);
        for (int i = 0; i < 6 && set.truncated; ++i)
        {
            size *= 0.92f;
            set = ui::paragraph_lines(font, text, size, width, lines);
        }
        if (set.truncated)
            set = ui::name_lines(font, text, size, width, lines);
        lines_about(font, set.lines, cx, cy, size, colour, tracking);
    }
    // Lines of text with their middle at a point.
    static constexpr float kLeading = 1.16f;
    void lines_about(const ui::FontRef &font, const std::vector<std::string> &all, float cx,
                     float cy, float size, Color colour, float tracking = 0.0f) const
    {
        const float leading = size * kLeading;
        const float count = static_cast<float>(all.size());
        float y = cy - (count - 1.0f) * 0.5f * leading + size * 0.36f;
        for (const std::string &one : all)
        {
            ui::text(list, font, one, cx, y, size, colour.with_alpha(lettering), gfx::Align::center,
                     tracking);
            y += leading;
        }
    }
    // One line as wide as it may be and no taller than size.
    void line(const ui::FontRef &font, std::string_view text, float cx, float cy, float size,
              float width, Color colour, float tracking = 0.0f) const
    {
        if (lettering <= 0.0f || text.empty())
            return;
        const float spaced = tracking * size;
        const float wide = font.font->measure(text, size, spaced);
        if (wide > width)
            size *= width / wide;
        ui::text(list, font, text, cx, cy + size * 0.36f, size, colour.with_alpha(lettering),
                 gfx::Align::center, tracking * size);
    }
    // The system's name pressed into the plastic: dark letters, their lower
    // edges lit.
    void pressed(float cx, float cy, float size, float width) const
    {
        const Color body = plastic();
        const bool pale = ui::contrast_ratio(body, kBlack) > 6.0f;
        line(fonts.semibold, art.mark, cx, cy + 1.0f, size, width, white(pale ? 0.45f : 0.12f),
             0.14f);
        line(fonts.semibold, art.mark, cx, cy, size, width,
             pale ? gfx::mix(body, kBlack, 0.52f) : gfx::mix(body, kWhite, 0.42f), 0.14f);
    }
};

// Light along the edges that face it, shade along the others.
void edges(const Ground &g, const Rect &a, float corner)
{
    const float thick = std::max(1.5f, g.across * 0.6f);
    const float in = corner * g.across;
    g.fill({a.x + in, a.y, a.w - 2.0f * in, thick}, 0.0f, white(0.34f), white(0.0f));
    g.fill({a.x, a.y + in, thick, a.h - 2.0f * in}, 0.0f, white(0.2f), white(0.06f));
    g.fill({a.x + a.w - thick, a.y + in, thick, a.h - 2.0f * in}, 0.0f, black(0.16f), black(0.32f));
    g.fill({a.x + in, a.y + a.h - thick, a.w - 2.0f * in, thick}, 0.0f, black(0.0f), black(0.4f));
}

// The box art on a label. Where the two are of about the same shape it fills
// the label, a little cut; a square cover on a wide label stands on it whole,
// over a dimmed copy that fills it. Without one, the game's colours, and its
// name where that is not written beside them.
void wear_cover(const Ground &g, const Rect &a, float corner, bool named = true)
{
    const MediumArt &art = g.art;
    if (art.cover == 0)
    {
        g.fill(a, corner, art.top, art.bottom);
        if (!named)
            return;
        const Color ink = ui::readable(kWhite, gfx::mix(art.top, art.bottom, 0.5f), 4.5f);
        g.words(g.fonts.semibold, art.name, a.cx(), a.cy(), std::min(a.h * 0.24f, a.w * 0.14f),
                a.w * 0.88f, 3, ink);
        return;
    }
    const float frame = (a.w / g.across) / std::max(a.h / g.down, 0.1f);
    const float picture = std::max(0.2f, art.cover_aspect);
    const Rect part = filling(art.cover_uv, picture, frame, 0.3f);
    const float unlike = picture / frame;
    if (unlike > 0.62f && unlike < 1.6f)
    {
        g.fill(a, corner, kWhite, kWhite, art.cover, part);
        return;
    }
    const Color dim = Color::rgb(0x5c5c5c);
    g.fill(a, corner, dim, dim, art.cover, part);
    Rect whole = a;
    if (picture < frame)
        whole.w = a.w * picture / frame;
    else
        whole.h = a.h * frame / picture;
    whole.x = a.cx() - whole.w * 0.5f;
    whole.y = a.cy() - whole.h * 0.5f;
    g.fill(whole, 0.0f, kWhite, kWhite, art.cover, art.cover_uv);
}

// A label let into the plastic: the recess round it, the art, the light on it.
void let_in(const Ground &g, const Rect &a, float corner)
{
    const float lip = 0.012f * g.r.w;
    const Color body = g.plastic();
    g.fill({a.x - lip, a.y - lip, a.w + 2.0f * lip, a.h + 2.0f * lip}, corner + 0.6f,
           gfx::mix(body, kBlack, 0.42f), gfx::mix(body, kBlack, 0.28f));
    wear_cover(g, a, corner);
    g.fill(a, corner, white(0.13f), white(0.0f));
}

// The light a disc throws back: two wedges, across from each other, with a
// little colour at their edges.
void disc_light(const Ground &g, float x, float y, float inner, float outer)
{
    if (g.lettering <= 0.0f)
        return;
    const Rect at = g.mm(x, y, 0.0f, 0.0f);
    const float radius = outer * g.across;
    const float thick = (outer - inner) * g.across;
    constexpr float kHalfTurn = 3.14159265f;
    for (const float side : {g.art.light, g.art.light + kHalfTurn})
    {
        for (int i = 0; i < 4; ++i)
        {
            const float in = 0.075f * static_cast<float>(i);
            g.list.arc(at.x, at.y, radius, thick, side + in, 0.62f - 2.0f * in,
                       white(0.045f * g.lettering), false);
        }
        g.list.arc(at.x, at.y, radius, thick, side - 0.1f, 0.1f,
                   Color::rgb(0x8fe3ff, 0.06f * g.lettering), false);
        g.list.arc(at.x, at.y, radius, thick, side + 0.62f, 0.1f,
                   Color::rgb(0xffb0ea, 0.06f * g.lettering), false);
    }
}

// A game's name over the hub of its disc, in one line or two. The print is
// narrower the higher up it is, and a long upper line ran out over the rim:
// two lines stand as much nearer to the hub as that takes, and on a small
// disc, where the hub leaves no room for it, they are shorter instead.
void name_on_disc(const Ground &g, float x, float y, float print, float hub, Color ink)
{
    if (g.lettering <= 0.0f || g.art.name.empty())
        return;
    const ui::FontRef &font = g.fonts.semibold;
    const float widest = print * 1.28f;
    struct Place
    {
        float up = 0.0f; // of the lines' middle, above the disc's
        float wide = 0.0f;
    };
    const auto place = [&](float size, int lines) -> Place
    {
        // From their middle to the top of the upper line's letters.
        const float half = (static_cast<float>(lines - 1) * 0.5f * Ground::kLeading + 0.42f) * size;
        const auto chord = [print](float up)
        { return 2.0f * std::sqrt(std::max(print * print - up * up, 0.0f)); };
        const float whole = std::sqrt(print * print - widest * widest * 0.25f) - half;
        const float near = hub + print * 0.05f + half;
        const float up = std::min((hub + print) * 0.52f, std::max(whole, near));
        return {up, std::min(widest, chord(up + half) * 0.98f)};
    };
    float size = print * 0.165f;
    for (int i = 0; size * g.down >= 4.0f; ++i)
    {
        Place at = place(size, 1);
        ui::ParagraphLines set =
            ui::paragraph_lines(font, g.art.name, size * g.down, at.wide * g.across, 2);
        if (set.lines.size() > 1)
        {
            at = place(size, 2);
            set = ui::paragraph_lines(font, g.art.name, size * g.down, at.wide * g.across, 2);
        }
        // Smaller before any of it is cut.
        if (!set.truncated || i == 6)
        {
            if (set.truncated)
                set = ui::name_lines(font, g.art.name, size * g.down, at.wide * g.across, 2);
            const Rect middle = g.mm(x, y - at.up, 0.0f, 0.0f);
            g.lines_about(font, set.lines, middle.x, middle.y, size * g.down, ink);
            return;
        }
        size *= 0.92f;
    }
}

// The printed side of a disc of this radius about a point, in millimetres.
void disc_face(const Ground &g, float x, float y, float radius, float hub, float hole)
{
    const MediumArt &art = g.art;
    const float print = radius - std::max(1.2f, radius * 0.03f);
    const float printed = art.print != 0 ? std::clamp(art.print_in, 0.0f, 1.0f) : 0.0f;
    g.round(x, y, radius, kSteel, kSteelDark);
    if (printed < 1.0f)
        g.round(x, y, print, art.top, art.bottom);
    if (printed > 0.0f)
        g.round(x, y, print, white(printed), Color::rgb(0xd8d8d8, printed), art.print,
                filling(gfx::kFullUv, std::max(0.2f, art.print_aspect), 1.0f));
    disc_light(g, x, y, hub, print);
    g.round(x, y, print, white(0.16f), white(0.0f));
    // The clear ring round its hole, and the hole.
    g.round(x, y, hub, Color::rgb(0xdfe4ec, 0.94f), Color::rgb(0xb7bdc9, 0.94f));
    g.round(x, y, hub * 0.78f, Color::rgb(0xf4f6fa, 0.9f), Color::rgb(0xcdd2dc, 0.9f));
    g.round(x, y, hole, kHole, kHole);
    if (printed >= 1.0f)
        return;
    // Nothing else is printed on it: the game's name over the hub, its
    // system's under it.
    const float bare = 1.0f - printed;
    const Color ink =
        ui::readable(kWhite, gfx::mix(art.top, art.bottom, 0.3f), 4.5f).with_alpha(bare);
    const Color foot =
        ui::readable(kWhite, gfx::mix(art.top, art.bottom, 0.8f), 4.5f).with_alpha(bare);
    name_on_disc(g, x, y, print, hub, ink);
    const Rect mark = g.mm(x, y + (hub + print) * 0.5f, radius * 0.95f, radius * 0.085f);
    g.line(g.fonts.semibold, art.mark, mark.x, mark.y, mark.h, mark.w, foot.with_alpha(0.82f),
           0.12f);
}

void draw_disc(const Ground &g)
{
    const float radius = g.shape().width * 0.5f;
    // The hub is the same on a small disc.
    disc_face(g, radius, radius, radius, 20.0f, 7.5f);
}

// The PSP's disc in its shell: round at the top, square at the foot, the
// disc behind a clear window.
void draw_umd(const Ground &g)
{
    const float w = g.shape().width;
    const float h = g.shape().height;
    const Color body = g.plastic();
    const Color low = gfx::mix(body, kBlack, 0.16f);
    const float middle = h * 0.5f;
    g.round(w * 0.5f, middle, middle, body, gfx::mix(body, low, 0.9f));
    g.fill(g.mm(0.0f, middle, w, h - middle), 0.0f, gfx::mix(body, low, 0.5f), low);
    g.fill(g.mm(0.0f, middle, w, h - middle), g.shape().corner, gfx::mix(body, low, 0.5f), low);
    g.round(w * 0.5f, middle, middle - 1.6f, gfx::mix(body, kBlack, 0.12f),
            gfx::mix(body, kBlack, 0.24f));
    disc_face(g, w * 0.5f, middle, middle - 3.0f, 10.5f, 4.0f);
    for (const float x : {w * 0.03f, w * 0.86f})
    {
        for (int i = 0; i < 3; ++i)
            g.flat(g.mm(x, h * 0.86f + 2.6f * static_cast<float>(i), w * 0.11f, 0.8f),
                   black(0.22f));
    }
}

// The plastic of a cartridge, before what is on it.
void draw_shell(const Ground &g)
{
    const MediumShape &shape = g.shape();
    const Color body = g.plastic();
    const Color low = gfx::mix(body, kBlack, 0.15f);
    const auto tone = [&](float down) { return gfx::mix(body, low, down); };
    switch (shape.moulding)
    {
    case Moulding::shoulders:
        // Round shoulders on a square foot.
        g.fill(g.part(0.0f, 0.0f, 1.0f, 0.62f), shape.corner, tone(0.0f), tone(0.62f));
        g.fill(g.part(0.0f, 0.4f, 1.0f, 0.6f), 2.0f, tone(0.4f), tone(1.0f));
        break;
    case Moulding::ribbed_left:
        g.fill(g.part(0.045f, 0.72f, 0.91f, 0.28f), shape.corner, tone(0.72f), tone(1.0f));
        g.fill(g.part(0.0f, 0.0f, 1.0f, 0.79f), shape.corner, tone(0.0f), tone(0.79f));
        break;
    case Moulding::name_above:
        g.fill(g.part(0.0f, 0.045f, 1.0f, 0.955f), shape.corner, tone(0.045f), tone(1.0f));
        g.fill(g.part(0.0f, 0.0f, 0.88f, 0.4f), shape.corner, tone(0.0f), tone(0.4f));
        break;
    default:
        g.fill(g.r, shape.corner, tone(0.0f), tone(1.0f));
        break;
    }
}

void draw_cartridge(const Ground &g)
{
    const MediumShape &shape = g.shape();
    const Color body = g.plastic();
    const Rect label = g.label();
    const float w = g.r.w;
    const float h = g.r.h;
    draw_shell(g);
    if (shape.moulding == Moulding::shoulders)
        edges(g, g.part(0.0f, 0.24f, 1.0f, 0.76f), 0.0f);
    else if (shape.moulding == Moulding::ribbed_left)
        edges(g, g.part(0.0f, 0.0f, 1.0f, 0.79f), shape.corner);
    else
        edges(g, g.r, shape.corner);
    const float beside = shape.label.x * 0.5f; // the middle of the plastic beside the label
    const float below = (shape.label.y + shape.label.h + 1.0f) * 0.5f;
    switch (shape.moulding)
    {
    case Moulding::ribbed_left:
        // The ribbed column where a thumb pulls it out, and an arrow that
        // says which way it goes in.
        g.fill(g.part(0.13f, 0.03f, 0.19f, 0.72f), 1.0f, black(0.12f), black(0.2f));
        g.ribs(g.part(0.145f, 0.04f, 0.16f, 0.7f), 16);
        g.list.triangle({g.r.cx() - w * 0.035f, g.r.y + h * 0.85f, w * 0.07f, h * 0.045f},
                        gfx::mix(body, kBlack, 0.3f), 0.0f, 3.14159265f);
        g.pressed(label.cx(), g.r.y + h * 0.752f, h * 0.034f, label.w * 0.8f);
        break;
    case Moulding::ribbed:
        for (const float x : {beside, 1.0f - beside})
        {
            const float wide = shape.label.x * 0.62f;
            g.fill(g.part(x - wide * 0.5f, 0.07f, wide, 0.86f), 1.4f, black(0.1f), black(0.2f));
            g.ribs(g.part(x - wide * 0.42f, 0.1f, wide * 0.84f, 0.8f), 10);
        }
        g.fill(g.part(shape.label.x, below - 0.075f, shape.label.w, 0.15f), 1.4f, black(0.14f),
               black(0.06f));
        g.pressed(g.r.cx(), g.r.y + h * below, h * 0.075f, label.w * 0.8f);
        break;
    case Moulding::shoulders:
        for (const float x : {beside * 0.8f, 1.0f - beside * 0.8f})
        {
            const Rect groove = g.part(x - 0.008f, 0.26f, 0.016f, 0.6f);
            g.fill(groove, 0.8f, black(0.36f), black(0.26f));
            g.flat({groove.x + groove.w, groove.y + 4.0f, std::max(1.0f, groove.w * 0.3f),
                    groove.h - 8.0f},
                   white(0.14f));
        }
        g.pressed(g.r.cx(), g.r.y + h * below, h * 0.075f, label.w);
        break;
    case Moulding::name_above:
    {
        // Ridges either side of the panel its name is on.
        const Rect panel = g.part(0.17f, 0.09f, 0.66f, 0.12f);
        g.ribs(g.part(0.03f, 0.07f, 0.11f, 0.16f), 5);
        g.ribs(g.part(0.86f, 0.07f, 0.11f, 0.16f), 5);
        g.fill(panel, panel.h * 0.5f / g.down, black(0.2f), black(0.08f));
        g.pressed(panel.cx(), panel.cy(), panel.h * 0.62f, panel.w * 0.84f);
        g.list.triangle({g.r.cx() - w * 0.045f, g.r.y + h * 0.922f, w * 0.09f, h * 0.045f},
                        gfx::mix(body, kBlack, 0.3f), 0.0f, 3.14159265f);
        break;
    }
    case Moulding::name_below:
    {
        // The step it goes into the machine by, and a raised grip along its
        // foot with ridges at both ends.
        g.flat(g.part(0.02f, 0.045f, 0.96f, 0.014f), black(0.3f));
        const float from = shape.label.y + shape.label.h + 0.045f;
        const Rect grip = g.part(0.015f, from, 0.97f, 0.985f - from);
        g.fill(grip, 1.5f, gfx::mix(body, kWhite, 0.08f), gfx::mix(body, kBlack, 0.06f));
        g.flat({grip.x + 3.0f, grip.y, grip.w - 6.0f, std::max(1.0f, h * 0.012f)}, white(0.2f));
        const Rect panel{g.r.cx() - w * 0.28f, grip.y + grip.h * 0.27f, w * 0.56f, grip.h * 0.46f};
        g.fill(panel, 0.6f, black(0.18f), white(0.08f));
        g.pressed(panel.cx(), panel.cy(), panel.h * 0.78f, panel.w * 0.92f);
        for (int i = 0; i < 5; ++i)
        {
            for (const float x : {grip.x + w * 0.03f, grip.x + grip.w - w * 0.115f})
            {
                const Rect ridge{x + static_cast<float>(i) * w * 0.018f, grip.y + grip.h * 0.22f,
                                 std::max(1.0f, w * 0.007f), grip.h * 0.56f};
                g.flat(ridge, black(0.3f));
                g.flat({ridge.x + ridge.w, ridge.y, std::max(1.0f, ridge.w * 0.6f), ridge.h},
                       white(0.12f));
            }
        }
        break;
    }
    case Moulding::lip:
    {
        const float lip = std::min(0.12f, shape.label.y * 0.52f);
        g.fill(g.part(0.02f, 0.012f, 0.96f, lip), 1.0f, white(0.12f), white(0.02f));
        g.flat(g.part(0.0f, lip + 0.014f, 1.0f, 0.012f), black(0.34f));
        g.flat(g.part(0.0f, lip + 0.026f, 1.0f, 0.007f), white(0.12f));
        g.pressed(g.r.cx(), g.r.y + h * below, h * 0.06f, label.w * 0.86f);
        break;
    }
    case Moulding::plain:
        g.flat(g.part(0.02f, below - 0.09f, 0.96f, 0.012f), black(0.28f));
        g.flat(g.part(0.02f, below - 0.078f, 0.96f, 0.008f), white(0.12f));
        g.pressed(g.r.cx(), g.r.y + h * (below + 0.01f), h * 0.07f, label.w * 0.86f);
        break;
    }
    let_in(g, label, 1.2f * shape.width / 100.0f);
}

void draw_card(const Ground &g)
{
    const MediumShape &shape = g.shape();
    const Color body = g.plastic();
    const Rect label = g.label();
    const float unit = shape.width / 100.0f; // a hundredth of its width, in millimetres
    // A card with its label below the middle goes in by its bare top end:
    // the contacts are there, on black.
    const bool bare_end = shape.label.y > 0.25f;
    if (shape.plastic == 0xdadce1)
        // The tab that keeps it out of the older machine.
        g.fill(g.part(0.94f, 0.05f, 0.1f, 0.13f), 1.0f, body, body);
    g.fill(g.r, shape.corner, body, gfx::mix(body, kBlack, 0.14f));
    edges(g, g.r, shape.corner);
    if (bare_end)
    {
        const Rect end = g.part(shape.label.x, 0.03f, shape.label.w, shape.label.y - 0.05f);
        g.fill(end, 1.2f, Color::rgb(0x1a1b1f), Color::rgb(0x101114));
        constexpr int kContacts = 30;
        const float step = end.w * 0.94f / static_cast<float>(kContacts);
        for (int i = 0; i < kContacts; ++i)
            g.fill({end.x + end.w * 0.03f + step * (static_cast<float>(i) + 0.2f),
                    end.y + end.h * 0.08f, step * 0.6f, end.h * 0.4f},
                   0.0f, Color::rgb(0xe2c46a), Color::rgb(0xa8893a));
        g.line(g.fonts.semibold, g.art.mark, end.cx(), end.y + end.h * 0.74f, end.h * 0.18f,
               end.w * 0.8f, white(0.75f), 0.12f);
    }
    else
    {
        const float below = (shape.label.y + shape.label.h + 1.0f) * 0.5f;
        g.pressed(g.r.cx(), g.r.y + g.r.h * below, g.r.h * 0.062f, label.w * 0.92f);
        // Two grooves along its foot, where its name leaves them room.
        for (const float y : {0.945f, 0.965f})
        {
            if (below < 0.9f)
                g.flat(g.part(0.3f, y, 0.4f, 0.008f), black(0.3f));
        }
    }
    let_in(g, label, 2.0f * unit);
}

// Paper stuck on a disk or a tape: the cover across its top, the game's name
// under it, in what is free there. All three are shares of its height.
void paper_label(const Ground &g, const Rect &a, float covered, float free, float letters)
{
    g.fill(a, 1.5f, kPaper, gfx::mix(kPaper, kBlack, 0.08f));
    wear_cover(g, {a.x, a.y, a.w, a.h * covered}, 1.5f, false);
    const Color ink = Color::rgb(0x23262e);
    g.words(g.fonts.hand, g.art.name, a.cx(), a.y + a.h * (covered + free * 0.46f), a.h * letters,
            a.w * 0.9f, free > letters * 2.4f ? 2 : 1, ink);
    g.flat({a.x + a.w * 0.05f, a.y + a.h * (1.0f - (1.0f - covered) * 0.14f), a.w * 0.9f,
            std::max(1.0f, a.h * 0.012f)},
           ink.with_alpha(0.25f));
}

void draw_disk(const Ground &g)
{
    const Color body = g.plastic();
    const Color low = gfx::mix(body, kBlack, 0.18f);
    // One corner is cut, so that it goes in only one way.
    g.fill(g.part(0.0f, 0.035f, 1.0f, 0.965f), g.shape().corner, body, low);
    g.fill(g.part(0.0f, 0.0f, 0.95f, 0.3f), g.shape().corner, body, gfx::mix(body, low, 0.3f));
    edges(g, g.r, g.shape().corner + 3.0f);
    // The way the shutter slides, the shutter, and what it covers.
    g.fill(g.part(0.2f, 0.0f, 0.68f, 0.34f), 1.0f, black(0.16f), black(0.24f));
    const Rect shutter = g.part(0.24f, 0.0f, 0.5f, 0.33f);
    g.fill(shutter, 1.0f, Color::rgb(0xd4d8df), Color::rgb(0x9da3ae));
    g.fill({shutter.x + shutter.w * 0.6f, shutter.y + shutter.h * 0.14f, shutter.w * 0.2f,
            shutter.h * 0.7f},
           0.8f, gfx::mix(body, kBlack, 0.5f), gfx::mix(body, kBlack, 0.3f));
    g.fill({shutter.x, shutter.y, shutter.w * 0.18f, shutter.h}, 0.0f, white(0.3f), white(0.08f));
    paper_label(g, g.label(), 0.7f, 0.3f, 0.108f);
    for (const float x : {0.02f, 0.93f})
        g.flat(g.part(x, 0.925f, 0.05f, 0.05f), kHole);
}

void draw_soft_disk(const Ground &g)
{
    const float w = g.shape().width;
    const float h = g.shape().height;
    const Color body = g.plastic();
    g.fill(g.r, g.shape().corner, gfx::mix(body, kWhite, 0.06f), body);
    edges(g, g.r, g.shape().corner);
    // The folds of its sleeve, the notch in its side.
    for (const float x : {0.045f, 0.947f})
        g.flat(g.part(x, 0.0f, 0.004f, 1.0f), white(0.1f));
    g.flat(g.part(0.0f, 0.955f, 1.0f, 0.004f), white(0.1f));
    g.flat(g.part(0.968f, 0.17f, 0.032f, 0.05f), kHole);
    // The disk itself shows in the middle, beside its index hole and in
    // the slot where it is read.
    const Color brown = Color::rgb(0x3a2f2b);
    g.round(w * 0.5f, h * 0.5f, 19.0f, gfx::mix(brown, kWhite, 0.14f), brown);
    g.round(w * 0.5f, h * 0.5f, 16.0f, Color::rgb(0xc9ccd3), Color::rgb(0x8f949e));
    g.round(w * 0.5f, h * 0.5f, 13.6f, kHole, kHole);
    g.round(w * 0.5f + 25.0f, h * 0.5f - 6.0f, 2.8f, brown, kHole);
    g.fill(g.mm(w * 0.5f - 5.5f, h * 0.72f, 11.0f, h * 0.24f), 5.5f, gfx::mix(brown, kWhite, 0.2f),
           brown);
    paper_label(g, g.label(), 0.28f, 0.72f, 0.26f);
}

void draw_quick_disk(const Ground &g)
{
    const float w = g.shape().width;
    const float h = g.shape().height;
    const Color body = g.plastic();
    const Color low = gfx::mix(body, kBlack, 0.14f);
    g.fill(g.r, g.shape().corner, body, low);
    edges(g, g.r, g.shape().corner);
    // Where it is read, and the hub that turns it.
    g.fill(g.mm(w * 0.5f - 6.0f, 0.0f, 12.0f, h * 0.24f), 1.5f, Color::rgb(0x4a3d33),
           Color::rgb(0x2e2722));
    g.round(w * 0.5f, h * 0.38f, 10.5f, gfx::mix(body, kBlack, 0.3f), gfx::mix(body, kBlack, 0.2f));
    g.round(w * 0.5f, h * 0.38f, 9.0f, kSteel, kSteelDark);
    g.round(w * 0.5f, h * 0.38f, 2.0f, kHole, kHole);
    g.round(w * 0.5f + 5.4f, h * 0.38f, 1.2f, kHole, kHole);
    g.flat(g.part(0.06f, 0.555f, 0.88f, 0.008f), black(0.2f));
    g.pressed(g.r.cx(), g.r.y + g.r.h * 0.958f, g.r.h * 0.04f, g.r.w * 0.5f);
    let_in(g, g.label(), 1.0f);
}

void draw_tape(const Ground &g)
{
    const float w = g.shape().width;
    const float h = g.shape().height;
    const Color body = g.plastic();
    g.fill(g.r, g.shape().corner, gfx::mix(body, kWhite, 0.08f), body);
    edges(g, g.r, g.shape().corner);
    // The raised foot where the heads come in.
    g.fill(g.part(0.18f, 0.8f, 0.64f, 0.2f), 1.5f, white(0.1f), white(0.03f));
    // Its name above the window, which would hide it.
    paper_label(g, g.label(), 0.29f, 0.23f, 0.14f);
    // The window and its two reels.
    g.fill(g.mm(w * 0.29f, h * 0.4f, w * 0.42f, h * 0.26f), 5.0f, Color::rgb(0x2b2d34),
           Color::rgb(0x17181c));
    for (const float x : {0.365f, 0.635f})
    {
        g.round(w * x, h * 0.53f, 5.4f, kSteel, kSteelDark);
        g.round(w * x, h * 0.53f, 3.0f, kHole, kHole);
    }
}

// An arcade game: the board that goes into the cabinet, with its chips, its
// contacts and the sticker that says what it is.
void draw_board(const Ground &g)
{
    const Color body = g.plastic();
    g.fill(g.part(0.0f, 0.0f, 1.0f, 0.94f), g.shape().corner, gfx::mix(body, kWhite, 0.08f),
           gfx::mix(body, kBlack, 0.16f));
    edges(g, g.part(0.0f, 0.0f, 1.0f, 0.94f), g.shape().corner);
    // Its traces: lines a shade lighter than the board.
    for (int i = 0; i < 9; ++i)
    {
        const float x = 0.05f + 0.105f * static_cast<float>(i);
        g.flat(g.part(x, 0.6f, 0.004f, 0.32f), gfx::mix(body, kWhite, 0.2f));
        g.flat(g.part(x, 0.6f, 0.05f, 0.005f), gfx::mix(body, kWhite, 0.2f));
    }
    // The contacts along its foot.
    g.fill(g.part(0.1f, 0.92f, 0.8f, 0.08f), 0.5f, gfx::mix(body, kBlack, 0.2f),
           gfx::mix(body, kBlack, 0.3f));
    for (int i = 0; i < 28; ++i)
        g.fill(g.part(0.112f + 0.0278f * static_cast<float>(i), 0.93f, 0.017f, 0.065f), 0.0f,
               Color::rgb(0xe8cd78), Color::rgb(0xb0903f));
    // Its chips, legs along both sides.
    struct Chip
    {
        float x;
        float y;
        float w;
        float h;
    };
    constexpr Chip kChips[] = {
        {0.07f, 0.12f, 0.2f, 0.1f},   {0.07f, 0.29f, 0.2f, 0.1f},   {0.07f, 0.46f, 0.2f, 0.1f},
        {0.09f, 0.68f, 0.17f, 0.16f}, {0.34f, 0.7f, 0.24f, 0.1f},   {0.64f, 0.68f, 0.13f, 0.16f},
        {0.83f, 0.14f, 0.09f, 0.3f},  {0.83f, 0.56f, 0.09f, 0.26f},
    };
    for (const Chip &chip : kChips)
    {
        const Rect a = g.part(chip.x, chip.y, chip.w, chip.h);
        const bool upright = chip.h > chip.w * 1.4f;
        const int legs = upright ? 9 : 8;
        for (int i = 0; i < legs; ++i)
        {
            const float at = (static_cast<float>(i) + 0.3f) / static_cast<float>(legs);
            const float thin = 0.4f / static_cast<float>(legs);
            const Rect leg = upright
                                 ? Rect{a.x - a.w * 0.12f, a.y + a.h * at, a.w * 1.24f, a.h * thin}
                                 : Rect{a.x + a.w * at, a.y - a.h * 0.14f, a.w * thin, a.h * 1.28f};
            g.flat(leg, Color::rgb(0xb9bec8));
        }
        g.fill(a, 0.6f, Color::rgb(0x2b2d33), Color::rgb(0x17181c));
        g.fill({a.x, a.y, a.w, std::max(1.0f, a.h * 0.06f)}, 0.0f, white(0.2f), white(0.0f));
    }
    for (const Point hole :
         {Point{0.03f, 0.045f}, Point{0.97f, 0.045f}, Point{0.03f, 0.88f}, Point{0.97f, 0.88f}})
    {
        g.round(g.shape().width * hole.x, g.shape().height * hole.y, 2.6f, Color::rgb(0xd9c98a),
                Color::rgb(0xb19f5c));
        g.round(g.shape().width * hole.x, g.shape().height * hole.y, 1.5f, kHole, kHole);
    }
    const Rect label = g.label();
    g.fill({label.x - 3.0f, label.y - 3.0f, label.w + 6.0f, label.h + 6.0f}, 1.0f, kPaper, kPaper);
    wear_cover(g, label, 0.6f);
    g.fill(label, 0.6f, white(0.1f), white(0.0f));
}

void draw_made(const Ground &g)
{
    switch (g.shape().kind)
    {
    case MediumKind::disc:
        return draw_disc(g);
    case MediumKind::umd:
        return draw_umd(g);
    case MediumKind::cartridge:
        return draw_cartridge(g);
    case MediumKind::card:
        return draw_card(g);
    case MediumKind::disk:
        return draw_disk(g);
    case MediumKind::soft_disk:
        return draw_soft_disk(g);
    case MediumKind::quick_disk:
        return draw_quick_disk(g);
    case MediumKind::tape:
        return draw_tape(g);
    case MediumKind::board:
        return draw_board(g);
    }
}

} // namespace

std::string medium_mark(std::string_view system)
{
    // Names that are too long for the plastic, or whose last part is not
    // what the machine is called.
    if (system == "Nintendo - Nintendo Entertainment System")
        return "NES";
    if (system == "Nintendo - Super Nintendo Entertainment System")
        return "SUPER NES";
    if (system == "Nintendo - Family Computer Disk System")
        return "DISK SYSTEM";
    if (system == "Sega - Master System - Mark III")
        return "MASTER SYSTEM";
    if (const std::size_t at = system.rfind(" - "); at != std::string_view::npos)
        system.remove_prefix(at + 3);
    std::string name(system);
    for (char &c : name)
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return name;
}

Color light_of(Color top, Color bottom)
{
    const Color own = gfx::mix(top, bottom, 0.3f);
    const float most = std::max({own.r, own.g, own.b});
    if (most < 0.03f)
        return Color::rgb(0x8c9cbc);
    const Color bright{own.r / most, own.g / most, own.b / most, 1.0f};
    return gfx::mix(bright, Color::rgb(0xffffff), 0.18f);
}

float medium_aspect(const MediumArt &art)
{
    const float made = art.shape.width / std::max(art.shape.height, 1.0f);
    if (art.picture == 0)
        return made;
    const float own = std::clamp(art.picture_aspect, 0.3f, 3.0f);
    return made + (own - made) * std::clamp(art.picture_in, 0.0f, 1.0f);
}

void draw_medium(gfx::DrawList &list, const ui::Fonts &fonts, const Rect &r, const MediumArt &art)
{
    if (r.w < 1.0f || r.h < 1.0f)
        return;
    const float in = art.picture != 0 ? std::clamp(art.picture_in, 0.0f, 1.0f) : 0.0f;
    // How far it stands up: what is written on it is read until it leans
    // back a fifth, and is gone when it leans back twice that.
    const float upright = r.h / r.w * medium_aspect(art);
    const Ground ground{list,
                        fonts,
                        art,
                        r,
                        r.w / std::max(art.shape.width, 1.0f),
                        r.h / std::max(art.shape.height, 1.0f),
                        std::clamp((upright - 0.6f) / 0.2f, 0.0f, 1.0f)};
    if (in < 1.0f)
        draw_made(ground);
    if (in <= 0.0f)
        return;
    const bool disc = art.shape.kind == MediumKind::disc;
    const float radius = art.shape.width * 0.5f;
    if (disc && in >= 1.0f)
        // Under it, for the pictures whose rim is clear.
        ground.round(radius, art.shape.height * 0.5f, radius * 0.985f, kSteel, kSteelDark);
    ground.fill(r, disc ? radius : 0.0f, white(in), Color::rgb(0xececec, in), art.picture);
    if (!disc)
        return;
    disc_light(ground, radius, art.shape.height * 0.5f, 17.0f, radius);
    ground.round(radius, art.shape.height * 0.5f, 6.6f, kHole.with_alpha(in), kHole.with_alpha(in));
}

} // namespace hui::orion
