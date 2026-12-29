// ORION Media Center - The full screen view.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/full_screen.hpp"

#include "core/i18n.hpp"
#include "ui/components/overlay.hpp"
#include "ui/symbols.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace hui::orion
{

using gfx::Color;
using gfx::Rect;

namespace
{

constexpr float kLeft = 96.0f; // the page's margins
constexpr float kRight = gfx::kVirtualWidth - 96.0f;

// The line at the top: the tabs, the icons and the clock, by their middle.
constexpr float kTopLine = 64.0f;
constexpr float kTopText = 28.0f;
constexpr float kTabPadding = 18.0f;
constexpr float kIcon = 56.0f;
constexpr float kIconGap = 14.0f;
constexpr float kClearGlyph = 30.0f;
constexpr float kQueryWidth = 340.0f;
// The tabs inside a tab, a line further down, and the row after them.
constexpr float kInnerLine = 118.0f;
constexpr float kInnerPadding = 14.0f;
constexpr float kTilesTop = 132.0f;
constexpr float kInnerRoom = 44.0f;
constexpr float kViewTop = 112.0f; // of a tab's own view, whose covers keep clear of their edge
constexpr float kTileGap = 12.0f;
constexpr float kTileGrow = 1.58f; // the tile in focus, as on the console's own row
constexpr float kTileCorner = 20.0f;
constexpr float kTileName = 30.0f;

// What is said of the title in focus stands on its buttons.
constexpr float kButtonTop = 868.0f;
constexpr float kButton = 64.0f;
constexpr float kButtonGap = 16.0f;
constexpr float kWordsWidth = 1000.0f;
constexpr float kSmallText = 22.0f;
constexpr float kNameLarge = 64.0f;
constexpr float kNameLeast = 40.0f;

// Its case, at the right.
constexpr Rect kCaseRoom{1190.0f, 368.0f, 620.0f, 576.0f};
constexpr float kCaseTurn = -0.5f;
constexpr float kCaseAway = 760.0f; // out of the screen, wherever its edge is

// Seconds the focus rests on a title before its words, and then its case,
// come: a quick run along the row shows none.
constexpr float kWordsRest = 0.12f;
constexpr float kCaseRest = 0.45f;

// A line of text of this size with its middle here has its baseline there.
constexpr float baseline(float middle, float size)
{
    return middle + size * 0.35f;
}

void set_button(ui::IconButton *button, ui::Symbol symbol)
{
    button->style.role = ui::ButtonRole::ghost;
    button->style.shape = ui::IconButtonShape::round;
    button->style.tip_placement = ui::TooltipPlacement::below;
    // What it opens has a cue of its own.
    button->style.sounds.activate = audio::Cue::count;
    button->icon = [symbol](ui::Canvas &canvas, const Rect &box, Color ink, float, float)
    { ui::draw_symbol(canvas.list, symbol, box, ink); };
}

// A name in two lines at most: a little smaller where it is long, and only
// where that is not enough without its middle.
struct NameLines
{
    std::vector<std::string> lines;
    float size = kNameLarge;
};
NameLines lines_of(const ui::Painter &paint, std::string_view name)
{
    const auto at = [&](std::string_view text, float size)
    {
        return ui::wrap_text(text, kWordsWidth, 99, [&](std::string_view part)
                             { return paint.heading_width(part, size); });
    };
    NameLines set;
    set.lines = at(name, set.size);
    while (set.lines.size() > 2 && set.size > kNameLeast)
    {
        set.size -= 8.0f;
        set.lines = at(name, set.size);
    }
    if (set.lines.size() > 2)
        set.lines = at(ui::shorten_part(name, name, 2.0f, [&](std::string_view text)
                                        { return static_cast<float>(at(text, set.size).size()); }),
                       set.size);
    return set;
}

} // namespace

FullScreen::FullScreen()
{
    tiles.style.mode = ui::CarouselMode::leading;
    // From one edge of the screen to the other: the one in focus rests at the
    // page's margin, and those before it leave past the edge.
    tiles.style.inset = tiles.style.peek = kLeft;
    tiles.style.stop_at_end = false; // the name beside the last one has its room too
    tiles.style.keep_size = true;
    tiles.style.edge_fade = 0.0f;
    tiles.style.gap = kTileGap;
    tiles.style.counter = false;
    tiles.style.card.text = ui::CardText::none;
    tiles.style.card.grow_from = 0.0f; // hung from their tops
    tiles.style.card.lift = 0.0f;
    tiles.style.card.focus_scale = kTileGrow;

    set_button(&search_, ui::Symbol::search);
    set_button(&settings_, ui::Symbol::settings);
    set_button(&options_, ui::Symbol::more);
    options_.style.role = ui::ButtonRole::secondary;
    options_.style.tip_placement = ui::TooltipPlacement::right;
    play_.style.full_width = false;
    play_.style.min_width = 200.0f;
    play_.style.sounds.activate = audio::Cue::count;
    play_.icon = [](ui::Canvas &canvas, const Rect &box, Color ink, float)
    { ui::draw_symbol(canvas.list, ui::Symbol::play, box, ink); };
    speak();
    set_layout(CoverShape::square, false);
    wear();
}

void FullScreen::speak()
{
    search_.tip = i18n::tr("Search");
    settings_.tip = i18n::tr("Settings");
    options_.tip = i18n::tr("More");
}

void FullScreen::set_theme(const ui::Theme &theme, const ui::Theme &covers,
                           const ui::CardLook &look, bool reduced_motion)
{
    theme_ = theme;
    PageInk page;
    page.set_look(theme);
    inks_ = page.inks();
    wear();
    style.reduced_motion = play_.style.reduced_motion = reduced_motion;
    for (ui::IconButton *button : {&search_, &settings_, &options_})
        button->style.reduced_motion = reduced_motion;
    tiles.style.theme = covers;
    tiles.style.card.ring = look.ring;
    tiles.style.card.glow = look.glow;
    // Corners made for a cover twice as wide would round a tile off.
    tiles.style.card.radius =
        std::min(look.radius >= 0.0f ? look.radius : theme.radius_card, kTileCorner);
    tiles.style.entrance_step = reduced_motion ? 0.0f : 0.03f;
    if (reduced_motion)
    {
        // The tile in focus is the larger one all the same: that is how the
        // row is laid out. It is so at once, with no glide.
        tiles.style.theme.omega = 60.0f;
        tiles.style.theme.damping = 1.0f;
    }
}

void FullScreen::set_inks(const PageInks &inks)
{
    inks_ = inks;
    wear();
}

void FullScreen::set_picture(float amount, Color lightest)
{
    amount = tween::clamp01(amount);
    const bool same =
        lightest.r == lightest_.r && lightest.g == lightest_.g && lightest.b == lightest_.b;
    if (amount == picture_ && same)
        return;
    picture_ = amount;
    lightest_ = lightest;
    wear();
}

// The look's theme on what is behind the view: on a picture the page is the
// look's own, as dark as white needs it, and each ink that stands on it is
// drawn toward white until it can be read there.
void FullScreen::wear()
{
    const Color night = ui::readable(theme_.page, Color::rgb(0xffffff), 18.0f);
    const auto worn = [&](Color ink, Color ground, float least)
    { return gfx::mix(ink, ui::readable(ink, ground, least), picture_); };

    ui::Theme &theme = style.theme;
    theme = theme_;
    theme.page = gfx::mix(theme_.page, night, picture_);
    theme.page_text = worn(inks_.text, night, 12.0f);
    theme.page_text_muted = worn(inks_.muted, night, 7.0f);
    theme.page_halo = inks_.halo.with_alpha(1.0f - picture_);
    theme.page_halo_large = inks_.halo_large.with_alpha(1.0f - picture_);
    theme.accent = worn(inks_.accent, night, 3.0f);
    theme.focus = worn(inks_.focus, night, 3.0f);
    theme.on_secondary = worn(theme_.on_secondary, ui::opaque_over(night, theme_.secondary), 4.5f);
    // What a light picture needs beyond the usual veils (draw_veils()), of which
    // the end of a long name beside the tile has the least: two more, which are
    // both half there.
    constexpr float kThere = 0.4f;
    const float needed =
        veil_needed(ui::readable(inks_.text, night, 12.0f), night, lightest_, 4.5f, kThere);
    more_ = picture_ > 0.0f ? 2.0f * (1.0f - std::sqrt((1.0f - needed) / (1.0f - kThere))) : 0.0f;
    play_.style.theme = options_.style.theme = theme;
    // The icons belong to the line they are on: in the ink of the tabs and
    // the clock, and not in the colour the look has for a button.
    search_.style.theme = theme;
    search_.style.theme.primary = search_.style.theme.on_primary = theme.page_text;
    settings_.style.theme = search_.style.theme;
    glyphs_ = ui::GlyphStyle::frosted(theme.page_text, gfx::mix(inks_.ground, theme.page, picture_),
                                      theme.page_halo);
}

void FullScreen::set_layout(CoverShape shape, bool inner)
{
    if (shape == shape_ && inner == inner_)
        return;
    shape_ = shape;
    inner_ = inner;
    // Of about the same weight, whatever their shape.
    float width = 124.0f;
    float aspect = 1.0f;
    if (shape == CoverShape::portrait)
    {
        width = 108.0f;
        aspect = 5.0f / 7.0f;
    }
    else if (shape == CoverShape::landscape)
    {
        width = 168.0f;
        aspect = 7.0f / 5.0f;
    }
    tiles.style.item_width = width;
    tiles.style.card.art_aspect = aspect;
    const float top = kTilesTop + (inner ? kInnerRoom : 0.0f);
    tiles.set_bounds({0.0f, top, gfx::kVirtualWidth, tiles.preferred_height()});
}

float FullScreen::under_tabs(bool inner)
{
    return kViewTop + (inner ? kInnerRoom : 0.0f);
}

void FullScreen::style_tabs(ui::TabBarStyle *tabs, ui::TabBarStyle *inner)
{
    for (ui::TabBarStyle *row : {tabs, inner})
    {
        row->kind = ui::TabKind::underline;
        row->track = false;
        row->thickness = 0.0f;
        row->badges = false;
        row->on_page = true;
        row->focus_ring = true;
        row->gap = 4.0f;
    }
    tabs->height = 48.0f;
    tabs->text_size = kTopText;
    tabs->padding = kTabPadding;
    inner->height = 40.0f;
    inner->text_size = 21.0f;
    inner->padding = kInnerPadding;
}

void FullScreen::set_words(FullScreenWords words)
{
    if (words.id != words_.id)
        rest_ = 0.0f;
    words_ = std::move(words);
}

void FullScreen::enter()
{
    zone_ = Zone::tiles;
    tiles.enter();
}

float FullScreen::x_of(Zone zone) const
{
    switch (zone)
    {
    case Zone::search:
        return search_.bounds().cx();
    case Zone::settings:
        return settings_.bounds().cx();
    case Zone::tabs:
    case Zone::inner:
    case Zone::play:
    case Zone::options:
        return kLeft;
    case Zone::tiles:
        break;
    }
    return tiles.items().empty() ? gfx::kVirtualWidth * 0.5f : tiles.focus_rect().cx();
}

void FullScreen::go(Zone zone, ui::Feedback &feedback, bool back)
{
    zone_ = zone;
    ui::play_cue(feedback, style, back ? style.sounds.cancel : style.sounds.move, x_of(zone));
}

FullScreen::Asked FullScreen::handle(const InputFrame &input, ui::TabBar &tabs, ui::TabBar *inner,
                                     ui::Feedback &feedback)
{
    const Direction nav = input.nav;
    const bool sideways = nav == Direction::left || nav == Direction::right;
    const bool confirm = input.is_pressed(Action::confirm);
    const auto refuse = [&]()
    {
        ui::refuse(feedback, style, input, refusal_, x_of(zone_));
        return Asked::none;
    };
    const auto moved = [&](Zone zone)
    {
        go(zone, feedback);
        return Asked::none;
    };
    // Along a row of tabs, one at a time.
    const auto turn = [&](ui::TabBar &row, Asked asked)
    {
        const int direction = nav == Direction::right ? 1 : -1;
        return row.step(direction, input, feedback) == ui::Event::changed ? asked : Asked::none;
    };
    // An icon or a button: what it asks for, once it is pressed.
    const auto press = [&](auto &button, Asked asked)
    { return button.handle(input, feedback) == ui::Event::activated ? asked : Asked::none; };

    // Back to the row of games from everywhere.
    if (zone_ != Zone::tiles && input.is_pressed(Action::back))
    {
        go(Zone::tiles, feedback, true);
        return Asked::none;
    }
    switch (zone_)
    {
    case Zone::tiles:
        if (confirm && can_start())
        {
            play_.press();
            return Asked::play;
        }
        if (nav == Direction::up)
            return moved(inner != nullptr ? Zone::inner : Zone::tabs);
        if (nav == Direction::down)
            return can_start() ? moved(Zone::play) : refuse();
        if (sideways && tiles.items().empty())
            return refuse();
        if (sideways)
            tiles.handle(input, feedback);
        return Asked::none;
    case Zone::inner:
        if (sideways && inner != nullptr)
            return turn(*inner, Asked::inner_tab);
        if (nav == Direction::up)
            return moved(Zone::tabs);
        return nav == Direction::down || confirm ? moved(Zone::tiles) : Asked::none;
    case Zone::tabs:
        // Past the last tab are the icons, but not by holding on: that ends
        // at the last tab.
        if (nav == Direction::right && tabs.active() + 1 >= static_cast<int>(tabs.tabs().size()))
            return input.nav_repeat ? refuse() : moved(Zone::search);
        if (sideways)
            return turn(tabs, Asked::tab);
        if (nav == Direction::up)
            return refuse();
        if (nav == Direction::down)
            return moved(inner != nullptr ? Zone::inner : Zone::tiles);
        return confirm ? moved(Zone::tiles) : Asked::none;
    case Zone::search:
        if (sideways)
            return moved(nav == Direction::left ? Zone::tabs : Zone::settings);
        if (nav == Direction::down)
            return moved(Zone::tiles);
        return nav == Direction::up ? refuse() : press(search_, Asked::search);
    case Zone::settings:
        if (nav == Direction::left)
            return moved(Zone::search);
        if (nav == Direction::down)
            return moved(Zone::tiles);
        return nav != Direction::none ? refuse() : press(settings_, Asked::settings);
    case Zone::play:
        if (nav == Direction::right)
            return moved(Zone::options);
        if (nav == Direction::up)
            return moved(Zone::tiles);
        return nav != Direction::none ? refuse() : press(play_, Asked::play);
    case Zone::options:
        if (nav == Direction::left)
            return moved(Zone::play);
        if (nav == Direction::up)
            return moved(Zone::tiles);
        return nav != Direction::none ? refuse() : press(options_, Asked::options);
    }
    return Asked::none;
}

void FullScreen::place(const ui::Fonts &fonts, ui::TabBar *tabs, ui::TabBar *inner)
{
    gfx::DrawList none; // the painter only measures here
    const ui::Painter paint(none, fonts, style.theme);
    // The room the widest time needs, or the icons would move with the clock.
    float right = kRight;
    if (!clock_.empty())
    {
        const auto digit = [](char c) { return c >= '0' && c <= '9'; };
        std::string widest = clock_;
        // An hour of one digit, wherever a language writes it ("du. 8:07").
        const std::size_t colon = widest.find(':');
        if (colon != std::string::npos && colon > 0 && (colon < 2 || !digit(widest[colon - 2])))
            widest.insert(colon - 1, 1, '0');
        std::replace_if(widest.begin(), widest.end(), digit, '0');
        right -= paint.label_width(widest, kTopText) + 30.0f;
    }
    settings_.set_bounds({right - kIcon, kTopLine - kIcon * 0.5f, kIcon, kIcon});
    search_.set_bounds({right - 2.0f * kIcon - kIconGap, kTopLine - kIcon * 0.5f, kIcon, kIcon});
    query_from_ = search_.bounds().x;
    query_line_.clear();
    if (!query_.empty())
    {
        query_line_ = i18n::trf("“{0}”", {ui::fit_label(paint, query_, kTopText, kQueryWidth)});
        query_from_ -= paint.label_width(query_line_, kTopText) + 20.0f;
        if (query_clears_)
            query_from_ -= ui::button_width(ui::Button::circle, kClearGlyph) + 12.0f;
    }
    for (ui::TabBar *row : {tabs, inner})
    {
        if (row != nullptr)
            row->style.theme = style.theme;
    }
    const float from = kLeft - kTabPadding;
    tabs->set_bounds({from, kTopLine - 28.0f, query_from_ - 24.0f - from, 56.0f});
    tabs->set_focused(zone_ == Zone::tabs);
    if (inner != nullptr)
    {
        const float start = kLeft - kInnerPadding;
        inner->set_bounds({start, kInnerLine - 22.0f, 1200.0f - start, 44.0f});
        inner->set_focused(zone_ == Zone::inner);
    }
    play_.set_bounds({kLeft, kButtonTop, 560.0f, kButton});
    const Rect play = play_.rect(fonts);
    options_.set_bounds({play.x + play.w + kButtonGap, kButtonTop, kButton, kButton});
}

void FullScreen::update(float dt, bool on_top, const ui::Fonts &fonts, ui::TabBar *tabs,
                        ui::TabBar *inner)
{
    on_top_ = on_top;
    const bool on_button = zone_ == Zone::play || zone_ == Zone::options;
    if ((zone_ == Zone::inner && inner == nullptr) || (on_button && !can_start()))
        zone_ = Zone::tiles;

    // The words of another title take the place of these: out, then in. The
    // same title's (starred now, played meanwhile) are there at once.
    rest_ += dt;
    const float quick = style.reduced_motion ? 60.0f : 1.0f;
    const bool other = words_.id != said_.id;
    if (!other || (said_in_ <= 0.0f && rest_ >= kWordsRest))
        said_ = words_;
    const bool saying = !other && !said_.id.empty();
    said_in_ = std::clamp(said_in_ + (saying ? 6.0f : -9.0f) * quick * dt, 0.0f, 1.0f);
    play_.label = said_.app ? i18n::tr("Open") : i18n::tr("Play");

    // Its case the same way, after a longer look: in from the right, and out.
    const bool stands = case_wanted_ && !words_.id.empty() && case_id_ == words_.id;
    if (!stands && case_in_ <= 0.0f)
        case_id_ = case_wanted_ && rest_ >= kCaseRest ? words_.id : std::string();
    case_in_ = std::clamp(case_in_ + (stands ? 1.8f : -5.5f) * quick * dt, 0.0f, 1.0f);

    place(fonts, tabs, inner);
    search_.set_active(on_top && zone_ == Zone::search);
    settings_.set_active(on_top && zone_ == Zone::settings);
    play_.set_active(zone_ == Zone::play);
    options_.set_active(zone_ == Zone::options);
    tiles.set_active(zone_ == Zone::tiles);
    for (ui::IconButton *button : {&search_, &settings_, &options_})
        button->update(dt);
    play_.update(dt);
    tiles.update(dt);
    refusal_.update(dt, 9.0f);
}

std::optional<FullScreen::CaseStand> FullScreen::case_stand() const
{
    if (case_id_.empty() || case_in_ <= 0.0f)
        return std::nullopt;
    const float away = 1.0f - tween::cubic_out(case_in_);
    CaseStand stand;
    stand.room = kCaseRoom;
    stand.room.x += away * kCaseAway;
    stand.turn = kCaseTurn - away * 0.9f;
    return stand;
}

void FullScreen::draw_light(gfx::DrawList &scene, Color colour) const
{
    // Where the case will stand, before it does: it comes into the light.
    const auto pool = [&](float wide, float tall, float down, float soft, float strength)
    {
        scene.shadow(
            {kCaseRoom.cx() - wide * 0.5f, kCaseRoom.cy() + down - tall * 0.5f, wide, tall},
            std::min(wide, tall) * 0.5f, soft, colour.with_alpha(strength * case_in_));
    };
    pool(760.0f, 620.0f, -30.0f, 420.0f, 0.34f);
    pool(560.0f, 260.0f, 170.0f, 220.0f, 0.2f);
}

Rect FullScreen::menu_anchor() const
{
    return zone_ == Zone::play || zone_ == Zone::options ? options_.rect() : tiles.focus_rect();
}

void FullScreen::draw_veils(gfx::DrawList &scene, float amount) const
{
    if (amount <= 0.0f)
        return;
    const auto page = [&](float alpha) { return style.theme.page.with_alpha(alpha * amount); };
    const float width = gfx::kVirtualWidth;
    const float height = gfx::kVirtualHeight;
    // Under the tabs, and on past the row to the name beside the tile.
    scene.gradient_rect({0.0f, 0.0f, width, 260.0f}, 0.0f, page(0.62f), page(0.0f));
    scene.gradient_rect({0.0f, 0.0f, width, 520.0f}, 0.0f, page(0.5f), page(0.0f));
    // Under the words, at the left and at the foot.
    scene.gradient_rect_h({0.0f, 0.0f, 1300.0f, height}, 0.0f, page(0.6f), page(0.0f));
    scene.gradient_rect({0.0f, 480.0f, width, height - 480.0f}, 0.0f, page(0.0f), page(0.8f));
    if (more_ > 0.0f)
    {
        scene.gradient_rect({0.0f, 0.0f, width, 576.0f}, 0.0f, page(more_), page(0.0f));
        scene.gradient_rect_h({0.0f, 0.0f, 1600.0f, height}, 0.0f, page(more_), page(0.0f));
    }
}

void FullScreen::draw_corner(ui::Canvas &canvas, ui::Painter &paint) const
{
    canvas.list.push_text_halo(paint.page_halo());
    if (!query_line_.empty())
    {
        paint.label(query_line_, query_from_, baseline(kTopLine, kTopText), kTopText,
                    paint.page_text());
        if (query_clears_)
            ui::draw_button(canvas.list, canvas.fonts, glyphs_, ui::Button::circle,
                            query_from_ + paint.label_width(query_line_, kTopText) + 12.0f,
                            kTopLine, kClearGlyph);
    }
    paint.label(clock_, kRight, baseline(kTopLine, kTopText), kTopText, paint.page_text(),
                gfx::Align::right);
    search_.draw(canvas);
    settings_.draw(canvas);
    canvas.list.pop_text_halo();
}

void FullScreen::draw_name(ui::Canvas &canvas, ui::Painter &paint) const
{
    if (words_.name.empty())
        return;
    // Beside the tile, under the small ones, as they grow from one line.
    const Rect tile = tiles.focus_rect();
    const float x = tile.x + tile.w + 24.0f;
    canvas.list.push_opacity(style.reduced_motion ? 1.0f : tween::clamp01(rest_ / 0.16f));
    canvas.list.push_text_halo(paint.page_halo());
    paint.label(ui::fit_name(paint, words_.name, kTileName, kRight - x), x, tile.y + tile.h - 18.0f,
                kTileName, paint.page_text());
    canvas.list.pop_text_halo();
    canvas.list.pop_opacity();
}

void FullScreen::draw_words(ui::Canvas &canvas, ui::Painter &paint) const
{
    if (said_in_ > 0.0f)
    {
        const float seen = tween::smoothstep(said_in_);
        // Between the page's two inks: small, and on a picture.
        const Color quiet = gfx::mix(paint.page_text_muted(), paint.page_text(), 0.5f);
        const float rise = style.reduced_motion ? 0.0f : (1.0f - seen) * 10.0f;
        canvas.list.push_opacity(seen);
        canvas.list.push_text_halo(paint.page_halo());
        float y = kButtonTop - 38.0f + rise;
        if (!said_.history.empty())
        {
            paint.body(ui::fit_body(paint, said_.history, kSmallText, kWordsWidth), kLeft, y,
                       kSmallText, quiet);
            y -= 46.0f;
        }
        const NameLines name = lines_of(paint, said_.name);
        const float pitch = name.size * 1.12f;
        const auto count = static_cast<float>(name.lines.size());
        y -= pitch * std::max(count - 1.0f, 0.0f);
        const float kind = y - name.size * 0.78f - 20.0f;
        canvas.list.push_text_halo(paint.page_halo_large());
        for (const std::string &line : name.lines)
        {
            paint.heading(line, kLeft, y, name.size, paint.page_text());
            y += pitch;
        }
        canvas.list.pop_text_halo();
        paint.label(ui::fit_label(paint, said_.kind, kSmallText, kWordsWidth), kLeft, kind,
                    kSmallText, quiet);
        canvas.list.pop_text_halo();
        canvas.list.pop_opacity();
    }
    if (can_start())
    {
        play_.draw(canvas);
        options_.draw(canvas);
    }
}

void FullScreen::draw(ui::Canvas &canvas, const ui::TabBar &tabs, const ui::TabBar *inner,
                      const Shown &shown) const
{
    ui::Painter paint(canvas.list, canvas.fonts, style.theme, canvas.glass);
    draw_name(canvas, paint);
    if (shown.tabs > 0.0f)
    {
        canvas.list.push_opacity(shown.tabs);
        tabs.draw(canvas);
        if (inner != nullptr)
            inner->draw(canvas);
        canvas.list.pop_opacity();
    }
    if (shown.corner > 0.0f)
    {
        canvas.list.push_opacity(shown.corner);
        draw_corner(canvas, paint);
        search_.draw_tooltip(canvas);
        settings_.draw_tooltip(canvas);
        canvas.list.pop_opacity();
    }
    if (shown.words > 0.0f)
    {
        canvas.list.push_opacity(shown.words);
        draw_words(canvas, paint);
        // Its menu opens where the tip is.
        if (on_top_)
            options_.draw_tooltip(canvas);
        canvas.list.pop_opacity();
    }
}

} // namespace hui::orion
