// ORION Media Center - Component: GridView, a scrolling grid of cards with one gliding focus.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "ui/components/card.hpp"

#include <array>
#include <functional>
#include <string>
#include <vector>

namespace hui::ui
{

enum class GridWrap : std::uint8_t
{
    none, // every edge refuses (or exits, see GridStyle::exits)
    rows, // a row and a column each wrap onto themselves
    flow, // reading order: the end of a row continues on the next one
};

struct GridStyle : ComponentStyle
{
    CardLook card; // how a cell looks: art shape, text, focus treatment
    // ---- geometry ----
    int columns = 5;
    float cell_width = 0.0f;  // 0: the columns share the width
    float cell_height = 0.0f; // 0: what a card of that width needs
    float gap_x = 22.0f;
    float gap_y = 22.0f;
    // Room kept inside the bounds so the focused cell can grow and wear its
    // ring without being clipped. Negative: worked out from the card and theme.
    float padding = -1.0f;
    // ---- look ----
    bool scroll_thumb = true; // shown only when the grid overflows
    float edge_fade = 0.8f;   // a row cut by the clip fades over this share of its height
    float run_on = 0.0f;      // rows go on past the bounds by this much, as to the screen's foot
    float entrance_step = 0.035f; // seconds between cells arriving (a diagonal wave); 0 for none
    // ---- behaviour ----
    GridWrap wrap = GridWrap::none;
    EdgeExits exits;                // edges that hand the focus back; an exit beats the wrap
    bool select_on_confirm = false; // confirm toggles the item's check and reports `changed`
    bool pitch_by_row = true;       // lower rows sound lower
    // ---- sections (set_sections) ----
    float section_gap = 52.0f;  // room above a section's first row for its label
    float section_text = 20.0f; // the label's size
    bool section_rule = true;   // a hairline from the label to the right edge
};

// A run of cells under a label: it starts a new row at item `first`.
struct GridSection
{
    int first = 0;
    std::string label;
};

// A grid of cards: one focus that glides between cells, rows that scroll on a
// spring and fade at the edges, soft refusals on all four sides.
//
//   ui::GridView grid;
//   grid.style.theme = theme;
//   grid.style.columns = 6;
//   grid.style.card.art_aspect = 2.0f / 3.0f;       // posters
//   grid.set_items(items);                           // std::vector<ui::CardItem>
//   grid.set_bounds({96, 300, 1728, 600});
//   ...
//   if (grid.handle(input, feedback) == ui::Event::activated) open(grid.focus());
//   grid.update(dt);
//   grid.draw(canvas);
class GridView
{
  public:
    // cell is the cell's rectangle on screen, already scaled and lifted by
    // its focus; focus is 0..1.
    using Slot = std::function<void(Canvas &canvas, const gfx::Rect &cell, const CardItem &item,
                                    int index, float focus)>;

    GridStyle style;
    Slot content; // replaces the card: draw a cell yourself (the focus ring stays)
    CardArt art;  // replaces only the artwork of the default card
    // Where in the art's rectangle an item's picture is, where they are not
    // all of one shape.
    CardPlace art_place;
    // The colour of the light around the focused cell of a grid whose cells
    // are not CardItems (see set_count); alpha 0 keeps the theme's focus.
    using Accent = std::function<gfx::Color(int index)>;
    Accent accent;

    void set_items(std::vector<CardItem> items);
    // A grid over a data source: `count` cells and nothing kept per cell, so
    // the count may be in the tens of thousands. Every cell is drawn by the
    // `content` slot, which receives an empty item. set_items() ends it.
    void set_count(int count);
    // Groups the cells under labels (Games, Homebrew...): each section begins
    // a row of its own, its label above it. Sorted by `first`; an empty list
    // (the default, and what set_items() leaves) is one unlabelled run.
    void set_sections(std::vector<GridSection> sections);
    const std::vector<GridSection> &sections() const
    {
        return sections_;
    }
    int count() const
    {
        return virtual_count_ >= 0 ? virtual_count_ : static_cast<int>(items_.size());
    }
    const std::vector<CardItem> &items() const
    {
        return items_;
    }
    CardItem &item(int index)
    {
        return items_[static_cast<std::size_t>(index)];
    }
    // Call again after changing sizes in `style` to settle without a glide. With
    // cells of the same sizes the rows glide to where they rest in new bounds.
    void set_bounds(const gfx::Rect &bounds);
    const gfx::Rect &bounds() const
    {
        return bounds_;
    }

    int focus() const
    {
        return focus_;
    }
    // Moves the focus without sound; snap skips the glide (use it on open).
    void set_focus(int index, bool snap = true);
    // The same, with the focused row scrolled to the top of the view (as far
    // as the end of the list allows): a jump to the start of a section.
    void set_focus_at_top(int index);
    // An inactive grid keeps a faint ring; do not call handle() meanwhile.
    void set_active(bool active)
    {
        active_ = active;
    }
    // Replays the entrance animation.
    void enter();

    Event handle(const InputFrame &input, Feedback &feedback);
    void update(float dt);
    void draw(Canvas &canvas) const;

    // The edge the focus asked to leave through in the last handle() (see
    // GridStyle::exits), or Direction::none. handle() returned Event::none.
    Direction exit() const
    {
        return exit_;
    }
    int columns() const;
    int rows() const;
    // Where a cell is on screen right now (scroll applied, before its focus
    // scale).
    gfx::Rect cell_rect(int index) const;

  private:
    struct Layout
    {
        int columns = 1;
        int rows = 0;
        float cell_w = 0.0f;
        float cell_h = 0.0f;
        float pad_y = 0.0f;
        float pitch = 0.0f; // a row plus the gap under it
        int full_rows = 1;  // rows that are whole in the view
        float spare = 0.0f; // by which a whole row may be out of it (layout())
        gfx::Rect view;     // where the rows scroll
    };
    Layout layout() const;
    gfx::Rect content_rect(const Layout &at, int index) const;
    // Rows with sections are uneven: where each one starts, how long it is.
    void place() const;
    int row_of(int index) const;
    int column_of(int index) const;
    int row_start(int row) const;
    int row_length(int row) const;
    bool row_opens_section(int row) const;
    float row_y(const Layout &at, int row) const;        // its cells' top, in content space
    float scroll_for(const Layout &at, int top) const;   // with `top` the first row in view
    bool fits(const Layout &at, int top, int row) const; // whether `row` is whole then
    int last_top(const Layout &at) const;                // the first row at the list's end
    // Where the scroll stops with `top` the first row and `row` in view.
    float rest_at(const Layout &at, int top, int row) const;
    float content_height(const Layout &at) const;
    int step(const Layout &at, Direction direction, bool round) const;
    void retarget(bool snap);

    const CardItem &item_at(int index) const;
    gfx::Color accent_of(int index) const;

    std::vector<CardItem> items_;
    std::vector<GridSection> sections_;
    // Worked out from sections_ for a number of columns (placed_columns_ < 0:
    // stale); unused without sections.
    mutable int placed_columns_ = -1;
    mutable std::vector<int> row_starts_;   // each row's first index, then count()
    mutable std::vector<int> row_sections_; // each row: the section it opens, or -1
    mutable std::vector<int> row_headers_;  // labels at or above each row
    int virtual_count_ = -1;                // 0 or more: set_count() is in charge
    CardItem blank_;
    std::vector<float> checks_;
    gfx::Rect bounds_{0.0f, 0.0f, 800.0f, 500.0f};
    int focus_ = 0;
    int column_ = 0;               // the column the player chose; short rows do not overwrite it
    std::array<float, 5> sizes_{}; // of the cells, as the bounds were last set
    bool active_ = true;
    float age_ = 10.0f;
    Direction exit_ = Direction::none;
    Direction refused_ = Direction::none;
    Highlight highlight_; // in content space: scrolling must not make it lag
    int top_row_ = 0;     // the first row in view: the grid scrolls by whole rows
    tween::Spring scroll_;
    SpringColor glow_;
    tween::Spring active_amount_{1.0f, 0.0f, 1.0f};
    Pulse press_;
    Pulse refusal_;
};

} // namespace hui::ui
