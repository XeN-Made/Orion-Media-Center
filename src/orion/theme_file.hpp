// ORION Media Center - ORION theme files: a whole look as one JSON or .theme document.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "ui/theme.hpp"

#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace hui::orion
{

// How ORION's own pieces are drawn, beyond what the kit's Theme says.
enum class TabStyle : std::uint8_t
{
    pills, // a frosted track with a plate behind the active tab
    plain, // text only, the active tab lit and underlined (the home screen's way)
};
enum class FocusRing : std::uint8_t
{
    theme,  // the theme's own focus ring
    aurora, // a soft ring whose colour drifts through the spectrum
};
enum class Plates : std::uint8_t
{
    glass,   // the details and hint bars are frosted glass
    outline, // only their rim: no fill
    none,    // neither: the text and glyphs sit straight on the sky
};
struct Chrome
{
    TabStyle tabs = TabStyle::pills;
    FocusRing focus = FocusRing::theme;
    Plates plates = Plates::glass;
    bool badges = true;    // a coloured banner on each cover: GAME, HOMEBREW, MEDIA, PS4
    bool cover_rim = true; // a hairline of light around each cover
};
// ORION's own: plain tabs, the aurora ring, bare bars, banners, no rim.
Chrome orion_chrome();

// One theme. Built-in themes ship as files in the app folder
// (assets/themes/*.json); the player's live in <state_dir>/themes/*.json and
// are read the same way. docs/ORION_THEMES.md describes every key:
//
//   {
//     "format": "orion-theme", "version": 1,
//     "id": "nebula-noir", "name": "Nebula Noir", "author": "you",
//     "extends": "orion",
//     "page":    {"background": "galaxy", "colors": ["#000000", "#02040b", "#3a1f6a", "#0a4a66"]},
//     "palette": {"accent": "#ffc94a", "primary": "#ffc94a"},
//     "orion":   {"clouds": 80, "cover_corners": 28, "tabs": "plain"}
//   }
//
// Every key but id and name is optional: what a file leaves out comes from
// the theme it extends (ORION when it names none).
struct ThemeFile
{
    std::string id;          // lowercase letters, digits, '-' and '_'; unique
    std::string name;        // shown in Settings
    std::string author;      // optional
    std::string description; // optional, one line
    std::string family;      // the design language, as the kit names it
    std::string path;        // the file it came from; empty for one made in code
    bool user = false;       // from the player's folder, not the app's
    // The theme itself. Its id, name, family and summary point into the
    // strings above: call bind() after the struct has moved.
    ui::Theme theme{};
    // ORION's own knobs, which the kit's Theme does not have.
    float clouds = 1.0f;         // 0..2: drifting nebula clouds behind glass
    bool motion = true;          // the backdrop drifts
    float cover_corners = 22.0f; // radius of the covers
    Chrome chrome;

    void bind();
};

// The theme a file starts from: an already loaded file, else a kit theme
// with that id, else ORION. Supplied by the ThemeLibrary while it loads.
using ThemeResolver = std::function<const ThemeFile *(std::string_view id)>;

// Reads one theme document over `base` (what "extends" names, resolved by
// the caller). False, with *error saying why, for anything that is not a
// usable theme; *out is then untouched.
bool parse_theme(std::string_view text, const ThemeResolver &resolve, ThemeFile *out,
                 std::string *error);
// The same document as a .theme file, which is easier to write by hand:
// "key = value" lines, a [section] for each of the JSON's objects, and #
// comments (a "#" at the start of a line, or after a space with a space
// after it, so colours stay colours). Lists (colors, params) are separated
// by spaces or commas; true, false and numbers are themselves, anything else
// is text, quoted or not. With no id, the id comes from the name:
//
//   name    = Nebula Noir
//   extends = orion
//   [palette]
//   accent  = #ffc94a   # labels, counts
//
// Turns one into the JSON parse_theme reads. False, with *error naming the
// line, for a line it cannot read.
bool theme_text_to_json(std::string_view text, std::string *json, std::string *error);
// The complete document for a theme: every key written, nothing extended,
// so the file stands on its own.
std::string write_theme(const ThemeFile &file);
// A theme file for one of the kit's built-in themes.
ThemeFile from_kit(const ui::Theme &theme);
// "Nebula Noir!" -> "nebula-noir"; empty when nothing usable is left.
std::string theme_id_from_name(std::string_view name);
// Whether a shared theme may be called this: 1-40 lowercase letters, digits
// and '-', then ".theme". Nothing that could name another folder.
bool theme_file_name_ok(std::string_view file_name);

// Every theme ORION can wear, in the order Settings lists them: the app's
// own files first (ORION leading), then the player's.
class ThemeLibrary
{
  public:
    // Reads builtin_dir/*.json and *.theme, then user_dir's. When the app's folder
    // holds no theme files (a PC test run without them) the kit's themes are
    // used instead, so there is always something to wear.
    void load(const std::string &builtin_dir, const std::string &user_dir);

    std::size_t size() const
    {
        return themes_.size();
    }
    const ThemeFile &at(std::size_t index) const
    {
        return *themes_[index];
    }
    const ThemeFile *find(std::string_view id) const;
    // A theme kept in the player's folder under this id. One that is only
    // being tried on (preview_theme) is not kept, though find() gives it.
    bool kept(std::string_view id) const;
    // ORION's own theme: what an unknown id falls back to.
    const ThemeFile &fallback() const;
    // Files that were skipped, one line each: "<path>: <why>".
    const std::vector<std::string> &problems() const
    {
        return problems_;
    }

    // What a look saved as a theme is called, and the id its file is named
    // for. Two names may come to one id ("Sea blue", "Sea Blue!"), and a
    // theme left unnamed is called as the last one was: the theme that is
    // there stays, and the new one gets a number. Only a name typed again,
    // letter for letter, saves over what was saved under it.
    struct Naming
    {
        std::string id;
        std::string name;
    };
    Naming naming_for(std::string_view typed, std::string_view unnamed) const;
    // Writes the theme to user_dir/<id>.json and adds it (or replaces the
    // player's theme of that id). False, with *error, when it cannot.
    bool save_user_theme(ThemeFile file, std::string *error);
    // A shared theme, fetched (orion/theme_browser.hpp): `text` is checked as
    // a .theme whose id is the file's name without ".theme", written to
    // user_dir/<file_name> as it came and added (or put in place of the copy
    // fetched before). *id says which it is. False, with *error, for text
    // that is not a usable theme, an id a built-in theme or another file of
    // the player's has, or a folder that cannot be written.
    bool install_user_theme(std::string_view file_name, std::string_view text, std::string *id,
                            std::string *error);
    // The same theme tried on before it is kept: checked as above, written
    // nowhere. Until end_preview() (or the next one) find() gives it under
    // its id, ahead of a copy kept earlier; Settings does not list it.
    // Whatever wears it must be restyled after end_preview(): a ui::Theme
    // points into its file.
    bool preview_theme(std::string_view file_name, std::string_view text, std::string *id,
                       std::string *error);
    void end_preview()
    {
        preview_.reset();
    }

  private:
    void add(std::unique_ptr<ThemeFile> file);
    void read_dir(const std::string &dir, bool user);
    bool read_shared(std::string_view file_name, std::string_view text, ThemeFile *file,
                     std::string *error) const;

    std::unique_ptr<ThemeFile> preview_; // a shared theme being tried on

    std::vector<std::unique_ptr<ThemeFile>> themes_;
    std::vector<std::string> problems_;
    std::string user_dir_;
};

} // namespace hui::orion
