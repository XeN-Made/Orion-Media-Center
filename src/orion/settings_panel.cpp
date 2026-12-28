// ORION Media Center - ORION's Settings: a full screen of sections, with a page for every tab.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/settings_panel.hpp"

#include "core/i18n.hpp"
#include "core/letters.hpp"
#include "core/save_file.hpp"
#include "gfx/draw_list.hpp"
#include "library/emulators.hpp"
#include "orion/test_mode.hpp"
#include "orion/updates.hpp"
#include "ui/components/progress.hpp"
#include "ui/glyphs.hpp"

#include <algorithm>
#include <iterator>
#include <cmath>
#include <cstring>

#include <sys/stat.h>

namespace hui::orion
{

using i18n::tr;
using i18n::trf;

namespace
{

using gfx::Color;

// The height kept under the rows for a QR code (Box art, RomM).
constexpr float kCodeRoom = 232.0f;

enum : int
{
    kLanguage = 1,
    kSort,
    kView,
    kFullScreen,
    kFullLayout,
    kCasePictures,
    kCases3d,
    kReopen,
    kContinueRow,
    kGroupSystems,
    kAskPlayer,
    kAutostart,
    kReopenAfterRest,
    kPayloadInfo,
    kPayloadFolder,
    kRunSetup,
    kCheckUpdates,
    kAutoUpdate,
    kUpdateNow,
    kInstallUpdate,
    kAboutVersion,
    kWhatsNew,
    kAboutTitle,
    kAboutReleases,
    kAboutLog,
    kShareLogs,
    kLeaveShelf,
    kTabTheme,
    kBase,
    kBackground,
    kSky,
    kNebula,
    kClouds,
    kMotion,
    kGlass,
    kOpacity,
    kHighlight,
    kAccent,
    kCorners,
    kTabBar,
    kFocusRing,
    kBars,
    kBadges,
    kRim,
    kRestore,
    kSaveTheme,
    kBrowseThemes,
    kThemesAgain,
    kThemesHow,
    kThemesShare,
    kOwnBackground,
    kClearBackground,
    kPictureEffect,
    kChristmas,
    kNewTab,
    kArtAuto,
    kReturn,
    kGameBackgrounds,
    kBlurredCovers,
    kBackgroundStrength,
    kArtNow,
    kCaseBacks,
    kCaseBacksAgain,
    kLaunchAnimation,
    kArtKeyPage,
    kGridKey,
    kGridShape,
    kArtFolder,
    kAddRomFolder,
    kBackdropsInfo,
    kBackdropsAgain,
    kStateInfo,
    kThemesInfo,
    kFolderSystem,
    kFolderRemove,
    kMusicVolume,
    kTitleVolume,
    kSfxVolume,
    kUiVolume,
    kNowPlaying,
    kNextSong,
    kTitleMusic,
    kMusicFolder,
    kBrowseUse,
    kBrowseUp,
    kBrowseType,
    kScanEmulators,
    kRommServer,
    kRommPair,
    kRommSync,
    kRommShow,
    kRommBrowse,
    kRommPage,
    kRommFolder,
    kEveryVersion,
    kAppInfo,
    kAppStarts,
    // A tab's page.
    kPageShow,
    kPageTheme,
    kPageCover,
    kPageSort,
    kPageView,
    kPageLabel,
    kPageCore,
    kPageParent,
    kPageNewInside,
    kPageRename,
    kPageLeft,
    kPageRight,
    kPageDelete,
    kNewLabel,
    kAddShare,
    kScanShares,
    kSharePage,
    kShareAddress,
    kShareUser,
    kShareRemove,
    kShareInstall,
    kFindShares,
    kStopInstall,
    kConsoleShare,
    kConsoleShareUser,
    kConsoleSharePassword,
    kLabelPreview,
    kLabelText,
    kLabelFill,
    kLabelInk,
    kLabelReset,
    kLabelDelete,
    kPlainEnd,
    // The rows below are a base plus an index. The bases sit far apart and
    // well above the plain ids: once the plain ids passed 100 they answered
    // for the first tabs' rows (issue #27).
    kTabRow = 10000,       // + the tab's index in tabs_
    kSystemRow = 20000,    // + the system's index: on or off
    kCoreRow = 30000,      // + the system's index: which core
    kRomFolderRow = 40000, // + the folder's index in prefs.rom_folders
    kEmulatorRow = 50000,  // + the emulator's index in emulator_->apps
    kOwnFolderRow = 60000, // + the index of a folder the emulator looks in by itself
    kMissingRow = 70000,   // + the index of a known emulator that is not installed
    kBrowseRow = 80000,    // + the folder's index in browse_folders_ (or in places_)
    kDriveRow = 90000,     // + the drive's index in drives_
    kLabelRow = 100000,    // + the label's index in label_rows_
    kShareRow = 110000,    // + the drive's index in shares_
    kSharedRow = 120000,   // + the shared theme's index in shared_
};
static_assert(kPlainEnd < kTabRow, "a plain row id would answer for a tab's row");

// The emulator a game folder is for: empty in the prefs is RetroArch.
std::string folder_key(const RomFolder &folder)
{
    return folder.emulator.empty() ? std::string("retroarch") : folder.emulator;
}

// Where box art can live (prefs.hpp), or a folder the player types.
constexpr const char *kArtPlaces[] = {kArtPlaceNames[0], kArtPlaceNames[1], kArtPlaceNames[2],
                                      i18n::marked("Your own folder")};

constexpr const char *kCoverNames[] = {i18n::marked("Fit the pictures"), i18n::marked("Square"),
                                       i18n::marked("Portrait (5:7)"),
                                       i18n::marked("Landscape (7:5)")};

const char *section_name(SettingsPanel::Section section)
{
    switch (section)
    {
    case SettingsPanel::Section::library:
        return i18n::marked("Library");
    case SettingsPanel::Section::tabs:
        return i18n::marked("Tabs");
    case SettingsPanel::Section::labels:
        return i18n::marked("Labels");
    case SettingsPanel::Section::emulators:
        return i18n::marked("Emulators");
    case SettingsPanel::Section::art:
        return i18n::marked("Box art");
    case SettingsPanel::Section::storage:
        return i18n::marked("Storage");
    case SettingsPanel::Section::sound:
        return i18n::marked("Sound");
    case SettingsPanel::Section::romm:
        return "RomM";
    case SettingsPanel::Section::network:
        return i18n::marked("Network drives");
    case SettingsPanel::Section::system:
        return i18n::marked("System");
    case SettingsPanel::Section::about:
        return i18n::marked("About");
    default:
        return i18n::marked("Appearance");
    }
}

// The place of a key among those of a choice; one that is not there: the first.
template <std::size_t N> int place_of(const char *const (&keys)[N], const std::string &key)
{
    const auto *const at = std::find(std::begin(keys), std::end(keys), key);
    return at == std::end(keys) ? 0 : static_cast<int>(at - std::begin(keys));
}

int view_index(const std::string &key)
{
    return place_of(kViewKeys, key);
}

int sort_index(const std::string &key)
{
    for (int i = 0; i < kSortCount; ++i)
    {
        if (key == kSortKeys[i])
            return i;
    }
    return 0;
}

// A row of Appearance that gives the look a colour, or a pair of them.
struct ColourRow
{
    int id;
    const char *label;
    const char *description;
    std::span<const Swatch> (*swatches)();
    Color Look::*first;
    Color Look::*second; // nullptr: one colour
};

constexpr ColourRow kColourRows[] = {
    {kSky, i18n::marked("Sky"), i18n::marked("The colour of empty space"), skies, &Look::sky_top,
     &Look::sky_bottom},
    {kNebula, i18n::marked("Nebula"),
     i18n::marked("The glow in the sky, and the clouds that drift through it"), nebulas,
     &Look::nebula, &Look::nebula_far},
    {kGlass, i18n::marked("Glass tint"), i18n::marked("The colour frosted panels are tinted with"),
     glasses, &Look::glass, nullptr},
    {kHighlight, i18n::marked("Highlight"), i18n::marked("The selected tab and the focused key"),
     highlights, &Look::highlight, nullptr},
    {kAccent, i18n::marked("Accent"), i18n::marked("Labels, counts and the text cursor"), accents,
     &Look::accent, nullptr},
};

const ColourRow *colour_row(int id)
{
    const auto *const row = std::find_if(std::begin(kColourRows), std::end(kColourRows),
                                         [id](const ColourRow &one) { return one.id == id; });
    return row != std::end(kColourRows) ? row : nullptr;
}

// Which of a row's swatches a look wears, or -1: a colour none of them has, a
// theme's own or one edited by hand in theme.json.
int swatch_index(const ColourRow &row, const Look &look)
{
    const std::span<const Swatch> swatches = row.swatches();
    for (std::size_t i = 0; i < swatches.size(); ++i)
    {
        if (same_rgb(look.*row.first, Color::rgb(swatches[i].first)) &&
            (row.second == nullptr || same_rgb(look.*row.second, Color::rgb(swatches[i].second))))
            return static_cast<int>(i);
    }
    return -1;
}

void wear(Look *look, const ColourRow &row, Color first, Color second)
{
    const float glass = look->glass.a; // how clear the glass is has a row of its own
    look->*row.first = first;
    look->glass.a = glass;
    if (row.second != nullptr)
        look->*row.second = second;
}

void wear(Look *look, const ColourRow &row, const Look &from)
{
    wear(look, row, from.*row.first, row.second != nullptr ? from.*row.second : Color());
}

// Where a colour is among those a label can have: ORION's own comes first for
// a built-in label's, then the palette. -1: one set by hand in library.json.
int label_colour_index(std::uint32_t colour, bool custom)
{
    if (!custom && colour == kOwnColour)
        return 0;
    const std::span<const Swatch> colours = label_colours();
    for (std::size_t i = 0; i < colours.size(); ++i)
    {
        if (colour == colours[i].first)
            return static_cast<int>(i) + (custom ? 0 : 1);
    }
    return -1;
}

} // namespace

SettingsPanel::SettingsPanel()
{
    sheet_.style.edge = ui::SheetEdge::right;
    sheet_.style.size = gfx::kVirtualWidth; // the whole screen, less the margin
    sheet_.style.margin = 28.0f;            // floats, fully rounded: a pane of glass
    // Rows of text want a calmer glass than the keyboard: more frost over
    // the covers behind, which still show through as colour.
    sheet_.style.frost = 0.65f;
    sheet_.style.scrim = 0.35f;
    sheet_.style.title_size = 40.0f;
    sheet_.style.handle = false; // nothing to drag: it fills the screen
    width_.snap(gfx::kVirtualWidth);
    sheet_.set_title(tr("Settings"));
    sheet_.content = [this](ui::Canvas &canvas, const gfx::Rect &, float opacity)
    { draw_content(canvas, opacity); };

    nav_.style.expanded_width = 340.0f;
    nav_.style.row_height = 66.0f;
    nav_.style.text_size = 26.0f;
    nav_.style.icon_size = 0.0f; // words only
    nav_.style.label_gap = 0.0f;
    nav_.style.panel = false; // the sheet is the panel

    form_.style.on_page = false;
    form_.style.row_height = 72.0f;
    form_.style.header_height = 58.0f;
    form_.style.label_size = 25.0f;
    form_.style.value_size = 24.0f;
    form_.style.description_size = 20.0f;
    form_.style.description_lines = 5;  // whole in every language and face
    form_.style.control_width = 420.0f; // room for theme names
    // The drive rows draw a bar of how full the drive is beside "free of".
    form_.style.trailing_marked = true;
    form_.trailing = [this](ui::Canvas &canvas, const gfx::Rect &control, const ui::FormRow &row,
                            float) { draw_trailing(canvas, control, row); };
}

// A row's own control: a label as it shows (Labels), or a drive's space.
void SettingsPanel::draw_trailing(ui::Canvas &canvas, const gfx::Rect &control,
                                  const ui::FormRow &row) const
{
    for (const auto &[id, look] : pills_)
    {
        if (id != row.id)
            continue;
        // As the covers wear it (the library's banner): a pill, its text
        // set wide.
        const ui::FontRef &font = canvas.fonts.semibold;
        constexpr float kSize = 17.0f;
        constexpr float kTracking = 1.8f;
        const float width = font.font->measure(look.text, kSize, kTracking) + kTracking + 26.0f;
        const gfx::Rect pill{control.x + control.w - width, control.y + control.h * 0.5f - 16.0f,
                             width, 32.0f};
        canvas.list.rounded_rect(pill, 16.0f, Color::rgb(look.fill));
        ui::text(canvas.list, font, look.text.c_str(), pill.cx(), pill.y + 22.0f, kSize,
                 Color::rgb(look.ink), gfx::Align::center, kTracking);
        return;
    }
    draw_drive(canvas, control, row);
}

// The control of a drive row: how full it is, then what is free of what.
void SettingsPanel::draw_drive(ui::Canvas &canvas, const gfx::Rect &control,
                               const ui::FormRow &row) const
{
    const int index = row.id - kDriveRow;
    if (index < 0 || index >= static_cast<int>(drives_.size()))
        return;
    const DriveSpace &space = drives_[static_cast<std::size_t>(index)].space;
    const ui::Theme &theme = form_.style.theme;
    ui::Painter paint(canvas.list, canvas.fonts, theme, canvas.glass);
    const float used = space.capacity == 0
                           ? 0.0f
                           : static_cast<float>(static_cast<double>(space.capacity - space.free) /
                                                static_cast<double>(space.capacity));
    const float size = form_.style.value_size;
    const float baseline = control.y + control.h * 0.5f + size * 0.35f;
    const float width = paint.label(
        trf("{0} free of {1}", {format_bytes(space.free), format_bytes(space.capacity)}),
        control.x + control.w, baseline, size, theme.text_muted, gfx::Align::right);
    const float bar = control.w - width - 18.0f;
    if (bar > 40.0f)
        paint.progress({control.x, control.y + control.h * 0.5f - 6.0f, bar, 12.0f}, used);
}

void SettingsPanel::set_theme(const ui::Theme &theme, bool reduced_motion)
{
    // A screen full of text wants denser glass than the library: the player's
    // tint, but at least this opaque, so bright covers behind it become
    // colour rather than shapes under the rows.
    ui::Theme denser = theme;
    if (denser.style == ui::SurfaceStyle::glass)
        denser.surface = gfx::mix(denser.page, denser.surface, 0.35f)
                             .with_alpha(std::max(0.82f, denser.surface.a));
    sheet_.style.theme = form_.style.theme = nav_.style.theme = denser;
    sheet_.style.reduced_motion = form_.style.reduced_motion = nav_.style.reduced_motion =
        reduced_motion;
}

void SettingsPanel::open(const Look &look, const LibraryPrefs &prefs, ui::Feedback &feedback)
{
    page_.clear();
    in_rows_ = false;
    forget_looks();
    build_nav();
    show(sections_.front(), look, prefs);
    sheet_.open(feedback);
    layout();
    nav_.enter();
    leave_rows();
}

void SettingsPanel::open_tab(const std::string &key, const Look &look, const LibraryPrefs &prefs,
                             ui::Feedback &feedback)
{
    forget_looks();
    build_nav();
    show(Section::tabs, look, prefs);
    page_ = tab_entry(key) != nullptr ? key : std::string();
    build(look, prefs);
    sheet_.open(feedback);
    layout();
    nav_.enter();
    enter_rows(true);
}

bool SettingsPanel::open_at(Section section, const Look &look, const LibraryPrefs &prefs,
                            ui::Feedback &feedback, Change row)
{
    build_nav();
    if (std::find(sections_.begin(), sections_.end(), section) == sections_.end())
        return false;
    // Back from the picture browser the player goes on where they were.
    if (row != Change::choose_background)
        forget_looks();
    show(section, look, prefs);
    sheet_.open(feedback);
    layout();
    nav_.enter();
    enter_rows(true);
    if (row == Change::choose_background)
        form_.focus_row(kOwnBackground);
    else if (row == Change::scan_emulators)
        form_.focus_row(kScanEmulators);
    else if (row == Change::romm_browse)
        form_.focus_row(kRommBrowse);
    return true;
}

void SettingsPanel::forget_looks()
{
    left_looks_.forget();
    found_looks_.clear();
}

std::optional<SettingsPanel::Section> SettingsPanel::section_named(std::string_view name)
{
    for (int i = 0; i <= static_cast<int>(Section::about); ++i)
    {
        const auto section = static_cast<Section>(i);
        if (same_name(section_name(section), name))
            return section;
    }
    return std::nullopt;
}

void SettingsPanel::close(ui::Feedback &feedback)
{
    sheet_.close(feedback);
}

void SettingsPanel::refresh(const Look &look, const LibraryPrefs &prefs)
{
    const ui::Form::Place place = form_.place();
    const bool on_drive = !share_page_.empty();
    build(look, prefs);
    layout();
    form_.restore(place);
    if (on_drive && share_page_.empty())
    {
        // The drive is gone, and its page with it: the list, where it was.
        form_.focus_row(kAddShare);
        form_.focus_row(kShareRow + std::min(share_at_, static_cast<int>(shares_.size()) - 1));
    }
}

void SettingsPanel::build_nav()
{
    // Emulators always, so Scan for emulators is there before one is found.
    sections_ = {Section::library,   Section::tabs, Section::labels,
                 Section::emulators, Section::romm, Section::network};
    if (emulator_ != nullptr && !emulator_->systems.empty())
        sections_.push_back(Section::art);
    sections_.push_back(Section::storage);
    sections_.push_back(Section::appearance);
    if (app_settings_ != nullptr)
        sections_.push_back(Section::sound);
    sections_.push_back(Section::system);
    sections_.push_back(Section::about);
    std::vector<ui::NavEntry> entries;
    for (Section section : sections_)
    {
        ui::NavEntry entry;
        entry.label = tr(section_name(section));
        entries.push_back(std::move(entry));
    }
    nav_.set_entries(std::move(entries));
}

void SettingsPanel::rebuild_nav(const Look &look, const LibraryPrefs &prefs)
{
    build_nav();
    auto at = std::find(sections_.begin(), sections_.end(), section_);
    if (at == sections_.end())
    {
        section_ = Section::emulators;
        at = std::find(sections_.begin(), sections_.end(), section_);
    }
    const int index = static_cast<int>(at - sections_.begin());
    nav_.set_focus(index);
    nav_.set_current(index);
    if (!emulator_page_.empty() && page_app() == nullptr)
    {
        emulator_page_.clear();
        folder_page_ = -1;
    }
    refresh(look, prefs);
}

void SettingsPanel::layout()
{
    const gfx::Rect area = sheet_.content_rect();
    constexpr float kHints = 70.0f; // the button hints under everything
    nav_.set_bounds({area.x, area.y, 0.0f, area.h - kHints});
    // The rail of sections gives its room up as the sheet narrows.
    const float left = area.x + (nav_.style.expanded_width + 36.0f) * wide_;
    const float width = std::min(area.x + area.w - left, 1180.0f);
    form_.style.control_width = 340.0f + 80.0f * wide_;
    // Box art, RomM and About keep room under their rows for a code.
    const bool code = ((section_ == Section::art || section_ == Section::romm ||
                        (section_ == Section::network && share_page_.empty())) &&
                       key_qr_.size > 0) ||
                      (section_ == Section::about && logs_qr_.size > 0);
    form_.set_bounds({left, area.y, width, area.h - kHints - (code ? kCodeRoom : 0.0f)});
}

bool SettingsPanel::previewing() const
{
    return sheet_.is_open() && in_rows_ &&
           (section_ == Section::appearance || (section_ == Section::tabs && !page_.empty()) ||
            (section_ == Section::labels && !label_page_.empty()));
}

std::string SettingsPanel::preview_tab() const
{
    return previewing() && section_ == Section::tabs ? page_ : std::string();
}

void SettingsPanel::show(Section section, const Look &look, const LibraryPrefs &prefs)
{
    section_ = section;
    page_.clear();
    label_page_.clear();
    share_page_.clear();
    themes_page_ = false;
    emulator_page_.clear();
    folder_page_ = -1;
    browsing_ = false;
    const auto at = std::find(sections_.begin(), sections_.end(), section);
    const int index = at == sections_.end() ? 0 : static_cast<int>(at - sections_.begin());
    nav_.set_focus(index);
    nav_.set_current(index);
    build(look, prefs);
    layout();
    form_.set_focus(0);
}

void SettingsPanel::enter_rows(bool snap)
{
    in_rows_ = true;
    nav_.set_focused(false);
    form_.set_active(true);
    form_.set_focus(0, snap);
    form_.enter();
}

void SettingsPanel::leave_rows()
{
    in_rows_ = false;
    nav_.set_focused(true);
    form_.set_active(false);
}

void SettingsPanel::build(const Look &look, const LibraryPrefs &prefs)
{
    // In the language chosen now; the form keeps pointers to the words.
    sheet_.set_title(tr("Settings"));
    on_word_ = tr("On");
    off_word_ = tr("Off");
    form_.style.on_text = on_word_.c_str();
    form_.style.off_text = off_word_.c_str();
    form_.clear();
    pills_.clear();
    switch (section_)
    {
    case Section::library:
        build_library(prefs);
        break;
    case Section::labels:
        if (!label_page_.empty() && label_entry(label_page_) == nullptr &&
            (prefs.label(label_page_) == nullptr || !prefs.label(label_page_)->custom))
            label_page_.clear(); // gone
        if (label_page_.empty())
            build_labels(prefs);
        else
            build_label_page(prefs);
        break;
    case Section::tabs:
        if (page_.empty())
            build_tabs(prefs);
        else
            build_tab_page(prefs);
        break;
    case Section::emulators:
    {
        const library::EmulatorApp *app = page_app();
        if (app == nullptr)
            emulator_page_.clear();
        if (folder_page_ >= static_cast<int>(prefs.rom_folders.size()))
            folder_page_ = -1;
        if (app == nullptr)
            browsing_ = false;
        if (browsing_)
            build_browser();
        else if (app != nullptr && folder_page_ >= 0)
            build_folder_page(prefs);
        else if (app != nullptr)
            build_emulator_page(*app, prefs);
        else
            build_emulators(prefs);
        break;
    }
    case Section::art:
        build_art(prefs);
        break;
    case Section::storage:
        build_storage(prefs);
        break;
    case Section::sound:
        build_sound(prefs);
        break;
    case Section::appearance:
        build_appearance(look, prefs);
        break;
    case Section::romm:
        build_romm(prefs);
        break;
    case Section::network:
        build_network();
        break;
    case Section::system:
        build_system(prefs);
        break;
    case Section::about:
        build_about(prefs);
        break;
    }
}

void SettingsPanel::build_network()
{
    const auto open = std::find_if(shares_.begin(), shares_.end(),
                                   [&](const Share &s) { return s.id == share_page_; });
    if (open == shares_.end())
        share_page_.clear();
    if (!share_page_.empty())
    {
        share_at_ = static_cast<int>(open - shares_.begin());
        form_.add_header(tr("Network drives") + "  ·  " + share_address(*open));
        form_.add_value(kShareAddress, tr("Address"), share_address(*open));
        form_.add_value(kShareUser, tr("User"), open->user.empty() ? tr("Guest") : open->user);
        ui::FormRow &install = form_.add_action(kShareInstall, tr("Install from this drive…"));
        install.chevron = true;
        install.description = tr("PS5 games (folders, .ffpkg, .exfat, ZIP, 7z, RAR) and PS4 or "
                                 "PS5 packages (.pkg: games, add-ons, updates)");
        ui::FormRow &remove = form_.add_action(kShareRemove, tr("Remove this drive"));
        remove.danger = true;
        remove.description =
            tr("Its games leave the library; the ones already copied to the console stay");
        return;
    }
    form_.add_header(tr("Network drives"));
    if (!key_page_.empty())
        form_.add_value(kSharePage, tr("Add one from a phone or PC"), key_page_).description =
            tr("Scan the code below, or open this address on the same network");
    if (!installing_.empty())
    {
        ui::FormRow &stop =
            form_.add_action(kStopInstall, trf("Stop installing {0}", {installing_}));
        stop.danger = true;
        stop.description = tr("What was copied so far is deleted");
    }
    ui::FormRow &add = form_.add_action(kAddShare, tr("Add a network drive"));
    add.chevron = true;
    add.description = tr("A Windows share or a NAS (SMB): its address, user and password");
    ui::FormRow &find = form_.add_action(kFindShares, tr("Find drives on this network"));
    find.chevron = true;
    find.description =
        tr("The PCs and NAS drives sharing folders here, then the folders they share");
    if (!shares_.empty())
        form_.add_action(kScanShares, tr("Look for games again")).description =
            share_status_.empty() ? tr("Folders named for their systems: gba, snes, psx...")
                                  : share_status_;
    for (std::size_t i = 0; i < shares_.size(); ++i)
    {
        ui::FormRow &row =
            form_.add_action(kShareRow + static_cast<int>(i), share_address(shares_[i]));
        row.chevron = true;
        row.text = shares_[i].user.empty() ? tr("Guest") : shares_[i].user;
    }
    // The other way: this console's drives, opened from a PC.
    form_.add_header(tr("This console on the network"));
    ui::FormRow &shared =
        form_.add_toggle(kConsoleShare, tr("Share this console's drives"), console_share_.on);
    // Below the switch: what went wrong, else where a PC finds the drives.
    shared.description =
        console_share_.on && !console_share_problem_.empty() ? console_share_problem_
        : console_share_.on && !console_address_.empty()
            ? trf("On a PC, type \\\\{0} in File Explorer's address bar", {console_address_})
            : tr("Its storage and USB drives as network drives on a PC: copy games and files "
                 "both ways. It keeps going after ORION closes");
    ui::FormRow &user = form_.add_action(kConsoleShareUser, tr("User name"));
    user.chevron = true;
    user.text = console_share_.user;
    ui::FormRow &password = form_.add_action(kConsoleSharePassword, tr("Password"));
    password.chevron = true;
    password.text = console_share_.password.empty() ? tr("Not set") : std::string("••••••");
    password.description = tr("Windows asks for these when it connects");
}

void SettingsPanel::build_romm(const LibraryPrefs &prefs)
{
    form_.add_header("RomM");
    if (!key_page_.empty())
        form_.add_value(kRommPage, tr("Set it up from a phone or PC"), key_page_).description =
            tr("Open this address on a phone or PC on the same network: it takes the server's "
               "address and the pairing code");
    ui::FormRow &server = form_.add_action(kRommServer, tr("RomM server"));
    server.chevron = true;
    server.text = romm_address_.empty() ? tr("Not set") : romm_address_;
    server.description = tr("Its address with the port, like 192.168.1.20:8080 or "
                            "https://romm.example.com");
    ui::FormRow &pair = form_.add_action(kRommPair, tr("Pair with RomM"));
    pair.chevron = true;
    pair.text = romm_paired_ ? tr("Paired") : tr("Not paired");
    pair.description = tr("In RomM: your profile, Client tokens, a new token, Pair; then type the "
                          "code here");
    form_.add_header(tr("Games"));
    ui::FormRow &browse = form_.add_action(kRommBrowse, tr("Browse RomM games"));
    browse.chevron = true;
    browse.description = tr("A tab per system: tick the games to download, see which have saves");
    static const char *const kShowNames[] = {i18n::marked("Only ones not on the console"),
                                             i18n::marked("None")};
    const int show = prefs.romm_show == "off" ? 1 : 0;
    form_
        .add_choice(kRommShow, tr("RomM games in the library"),
                    i18n::tr_range(kShowNames, kShowNames + 2), show)
        .description = tr("A game already on the console (the same file, or the same name on the "
                          "same system) shows once, from the console");
    form_.add_action(kRommSync, tr("Refresh RomM's game list")).description =
        romm_status_.empty()
            ? tr("Asks RomM which games it has. A cover is fetched only for a game "
                 "your emulators have no art for, and a game only when you play "
                 "it")
            : romm_status_;
    form_.add_value(kRommFolder, tr("Downloaded games"), "/data/orion/romm/games").description =
        tr("A RomM game is kept here once you have played it");
}

void SettingsPanel::build_library(const LibraryPrefs &prefs)
{
    form_.add_header(tr("Library"));
    form_
        .add_choice(kSort, tr("Sort by"), i18n::tr_range(kSortNames, kSortNames + kSortCount),
                    sort_index(prefs.sort))
        .description = tr("The order of the covers, on every tab without an order of its own");
    form_
        .add_choice(kView, tr("View"), i18n::tr_range(kViewNames, kViewNames + kViewCount),
                    view_index(prefs.view))
        .description = tr("Grid of covers, big cases three to a screen, or a list");
    form_.add_toggle(kFullScreen, tr("Full screen"), prefs.full_screen).description =
        tr("Only your tabs and your games, without the bars. The touchpad turns it on and off");
    form_
        .add_choice(kFullLayout, tr("Full screen layout"),
                    i18n::tr_range(kFullLayoutNames, kFullLayoutNames + kFullLayoutCount),
                    place_of(kFullLayoutKeys, prefs.full_screen_layout))
        .description = tr("Automatic: an emulator's games in one row, like on the console's home "
                          "screen; every other tab in its own view");
    form_.add_toggle(kCasePictures, tr("Case pictures"), prefs.case_pictures).description =
        tr("Cases view puts each cover in a picture of its console's case; off draws a plain one");
    form_.add_toggle(kCases3d, tr("3D cases"), prefs.cases_3d).description =
        tr("Cases view shows each case with its depth and spine; Down turns one round to its "
           "back");
    form_.add_toggle(kLaunchAnimation, tr("Launch animation"), prefs.launch_animation).description =
        tr("Starting a game opens its case and loads its disc or cartridge");
    form_.add_toggle(kReopen, tr("Reopen on last tab"), prefs.reopen_last_tab).description =
        tr("ORION starts on the tab you left it on");
    form_.add_toggle(kContinueRow, tr("Continue playing"), prefs.continue_row).description =
        tr("A row of what you played last over the All tab's covers");
    form_.add_toggle(kLeaveShelf, tr("Moved titles leave shelf"), prefs.moved_leave_shelf)
        .description = tr("A title moved to your own tab leaves Games, Homebrew or Media");
}

// What is about the console and ORION as an app, not the library: its
// language, when it opens by itself, what it sends.
void SettingsPanel::build_system(const LibraryPrefs &prefs)
{
    form_.add_header(tr("System"));
    // The language first: everything after it reads in it.
    if (!languages_.empty())
    {
        std::vector<std::string> names;
        int chosen = 0;
        for (std::size_t i = 0; i < languages_.size(); ++i)
        {
            names.push_back(languages_[i].name);
            if (languages_[i].code == prefs.language)
                chosen = static_cast<int>(i);
        }
        form_.add_choice(kLanguage, tr("Language"), std::move(names), chosen).description =
            tr("Automatic follows the console's language");
    }
    form_.add_toggle(kReturn, tr("Return to ORION after a game"), prefs.return_on_close)
        .description = tr("Close a game from the PS button menu and ORION opens again");
    form_.add_toggle(kReopenAfterRest, tr("Open ORION after rest mode"), prefs.reopen_after_rest)
        .description = tr("When the console wakes on the home screen, ORION opens; a game left "
                          "running stays in front");
    form_.add_toggle(kAutostart, tr("Autoboot ORION after the jailbreak"), prefs.autostart)
        .description = tr("ORION opens on its own after each jailbreak, once the payload below is "
                          "in your autoloader");
    const std::size_t slash = payload_.rfind('/');
    form_.add_value(kPayloadInfo, tr("Autoboot payload"), payload_.substr(slash + 1));
    form_.add_value(kPayloadFolder, tr("In the folder"), payload_.substr(0, slash));
    ui::FormRow &setup = form_.add_action(kRunSetup, tr("Run setup again"));
    setup.chevron = true;
    setup.description = tr("The first-run steps: look, emulators, box art, autostart");
}

void SettingsPanel::build_about(const LibraryPrefs &prefs)
{
    form_.add_header(tr("ORION Media Center"));
    form_.add_value(kAboutVersion, tr("Version"), version_.empty() ? tr("Unknown") : version_);
    ui::FormRow &news = form_.add_action(kWhatsNew, tr("What's new"));
    news.chevron = true;
    news.description = tr("What changed in this version");
    form_.add_value(kAboutTitle, tr("Title ID"), title_id_);
    form_.add_value(kAboutReleases, tr("Releases"), kReleasesPage);
    if (!key_page_.empty())
        form_.add_value(kShareLogs, tr("Share your logs"), key_page_ + "/logs").description =
            tr("Something not working? Scan the code below or open this address on a phone or "
               "PC, and attach the file to your report");
    form_.add_header(tr("Updates"));
    if (!update_ready_.empty())
        form_.add_action(kInstallUpdate, trf("Install ORION {0}", {update_ready_})).description =
            tr("ORION closes, updates itself and opens again");
    form_.add_action(kUpdateNow, tr("Check now")).description =
        update_status_.empty() ? tr("Not checked yet") : update_status_;
    form_.add_toggle(kCheckUpdates, tr("Check for updates"), prefs.check_updates).description =
        tr("Each time ORION opens, it asks GitHub whether a newer ORION is out");
    form_.add_toggle(kAutoUpdate, tr("Download updates by themselves"), prefs.auto_update)
        .description = tr("A newer ORION is made ready in the background; ORION asks before it "
                          "installs it");
    form_.add_value(kAboutLog, tr("Update log"), "/data/orion/update/log.txt");
}

void SettingsPanel::build_tabs(const LibraryPrefs &prefs)
{
    form_.add_header(tr("Tabs"));
    ui::FormRow &add = form_.add_action(kNewTab, tr("New tab"));
    add.chevron = true;
    add.description = tr("A shelf of your own: move any game into it from its menu");
    form_.add_toggle(kGroupSystems, tr("Group emulator tabs"), prefs.group_systems).description =
        tr("One Emulators tab, with a row for each system that has games: L2 and R2 change system");
    for (std::size_t i = 0; i < tabs_.size(); ++i)
    {
        const TabEntry &tab = tabs_[i];
        ui::FormRow &row = form_.add_action(kTabRow + static_cast<int>(i), tab.name);
        row.key = "tab:" + tab.key;
        row.chevron = true;
        // What is special about it, at a glance.
        std::vector<std::string> notes;
        const library::System *system = system_of(tab.key);
        if (system != nullptr ? !prefs.system_enabled(system->name) : prefs.tab_hidden(tab.key))
            notes.push_back(tr("Hidden"));
        const std::string theme = prefs.tab_theme(tab.key);
        if (const ThemeFile *file =
                theme.empty() || themes_ == nullptr ? nullptr : themes_->find(theme))
            notes.push_back(file->name);
        if (prefs.tab_cover(tab.key) != CoverShape::automatic)
            notes.push_back(tr(kCoverNames[static_cast<int>(prefs.tab_cover(tab.key))]));
        if (!prefs.tab_sort(tab.key).empty())
            notes.push_back(tr(kSortNames[sort_index(prefs.tab_sort(tab.key))]));
        for (std::size_t n = 0; n < notes.size(); ++n)
            row.text += (n == 0 ? "" : ", ") + notes[n];
        row.description = tr("Theme, covers, sort and whether it shows");
    }
}

void SettingsPanel::build_tab_page(const LibraryPrefs &prefs)
{
    const TabEntry *tab = tab_entry(page_);
    if (tab == nullptr)
    {
        page_.clear();
        build_tabs(prefs);
        return;
    }
    form_.add_header(tr("Tabs") + "  ·  " + tab->name);
    const library::System *system = system_of(page_);
    {
        const bool shown =
            system != nullptr ? prefs.system_enabled(system->name) : !prefs.tab_hidden(page_);
        form_.add_toggle(kPageShow, tr("Show this tab"), shown).description =
            system != nullptr ? tr("Off hides the tab and its games everywhere")
                              : tr("Off takes it off the tab bar; nothing is deleted");
    }
    // Every tab can be renamed: the player's own here, a built-in one below.
    if (page_.rfind("tab:", 0) != 0)
    {
        ui::FormRow &rename = form_.add_action(kPageRename, tr("Rename"));
        rename.chevron = true;
        rename.description = tr("A name of your own on the tab bar; empty gives it its own back");
    }
    std::vector<std::string> themes = {tr("Main theme")};
    int theme = 0;
    const std::string chosen = prefs.tab_theme(page_);
    std::vector<std::string> names = theme_names();
    for (std::size_t i = 0; i < names.size(); ++i)
    {
        themes.push_back(names[i]);
        if (themes_ != nullptr && themes_->at(i).id == chosen)
            theme = static_cast<int>(i) + 1;
    }
    form_.add_choice(kPageTheme, tr("Theme"), std::move(themes), theme).description =
        tr("This tab can wear a theme of its own");
    form_
        .add_choice(kPageCover, tr("Cover shape"), i18n::tr_range(kCoverNames, kCoverNames + 4),
                    static_cast<int>(prefs.tab_cover(page_)))
        .description = tr("Square for console icons; the box's own shape for box art");
    std::vector<std::string> sorts = {
        trf("Default ({0})", {tr(kSortNames[sort_index(prefs.sort)])})};
    for (const std::string &name : i18n::tr_range(kSortNames, kSortNames + kSortCount))
        sorts.push_back(name);
    const std::string sort = prefs.tab_sort(page_);
    form_
        .add_choice(kPageSort, tr("Sort by"), std::move(sorts),
                    sort.empty() ? 0 : sort_index(sort) + 1)
        .description = tr("The order of the covers on this tab");
    std::vector<std::string> views = {
        trf("Default ({0})", {tr(kViewNames[view_index(prefs.view)])})};
    for (const std::string &name : i18n::tr_range(kViewNames, kViewNames + kViewCount))
        views.push_back(name);
    const std::string view = prefs.tab_view(page_);
    form_
        .add_choice(kPageView, tr("View"), std::move(views),
                    view.empty() ? 0 : view_index(view) + 1)
        .description = tr("Grid, Cases or List on this tab");
    // Default label: what its titles wear unless given one of their own,
    // ORION's labels and the player's alike.
    {
        std::vector<std::string> choices = {tr("Each its own")};
        tab_label_ids_ = {""};
        for (const LabelEntry &entry : label_entries_)
        {
            const Label *changed = prefs.label(entry.id);
            choices.push_back(changed != nullptr && !changed->text.empty() ? changed->text
                                                                           : entry.text);
            tab_label_ids_.push_back(entry.id);
        }
        for (const Label &label : prefs.labels)
        {
            if (!label.custom)
                continue;
            choices.push_back(label.text);
            tab_label_ids_.push_back(label.id);
        }
        const std::string chosen_label = prefs.tab_label(page_);
        int at = 0;
        for (std::size_t i = 1; i < tab_label_ids_.size(); ++i)
        {
            if (tab_label_ids_[i] == chosen_label)
                at = static_cast<int>(i);
        }
        form_.add_choice(kPageLabel, tr("Default label"), std::move(choices), at).description =
            tr("Titles on this tab wear it, unless you gave one a label of its own");
    }
    if (system != nullptr && emulator_ != nullptr && system->cores.size() >= 2)
    {
        std::vector<std::string> cores;
        int core = 0;
        for (std::size_t c = 0; c < system->cores.size(); ++c)
        {
            std::string name = system->cores[c];
            for (const library::Core &known : emulator_->cores)
            {
                if (known.file == system->cores[c])
                    name = known.name;
            }
            cores.push_back(std::move(name));
            if (system->cores[c] == prefs.system_core(system->name))
                core = static_cast<int>(c);
        }
        form_.add_choice(kPageCore, tr("Core"), std::move(cores), core).description =
            tr("The RetroArch core these games start with");
    }
    // Inside another tab: one of its sub-tabs (L2 and R2 under it).
    tab_parent_keys_.clear();
    if (LibraryPrefs::can_hold_tabs(page_))
    {
        bool holds = false;
        for (const TabPrefs &entry : prefs.tab_prefs)
            holds = holds || entry.parent == page_;
        if (!holds)
        {
            std::vector<std::string> places = {tr("None: on the tab bar")};
            tab_parent_keys_ = {""};
            int at = 0;
            const std::string now = prefs.tab_parent(page_);
            for (const TabEntry &tab : tabs_)
            {
                if (tab.key == page_ || !LibraryPrefs::can_hold_tabs(tab.key) ||
                    !prefs.tab_parent(tab.key).empty())
                    continue;
                if (tab.key == now)
                    at = static_cast<int>(tab_parent_keys_.size());
                places.push_back(tab.name);
                tab_parent_keys_.push_back(tab.key);
            }
            form_.add_choice(kPageParent, tr("Inside"), std::move(places), at).description =
                tr("Inside another tab, it is one of that tab's sub-tabs: L2 and R2 under it");
        }
    }
    // A tab that can hold others, and is inside none itself: a new one in it.
    if (LibraryPrefs::can_hold_tabs(page_) && prefs.tab_parent(page_).empty())
    {
        ui::FormRow &inside = form_.add_action(kPageNewInside, tr("New tab inside this one"));
        inside.chevron = true;
        inside.description = tr("One of this tab's sub-tabs: L2 and R2 reach it");
    }
    form_.add_action(kPageLeft, tr("Move left")).description = tr("Earlier on the tab bar");
    form_.add_action(kPageRight, tr("Move right")).description = tr("Later on the tab bar");
    if (page_.rfind("tab:", 0) == 0)
    {
        ui::FormRow &rename = form_.add_action(kPageRename, tr("Rename"));
        rename.chevron = true;
        ui::FormRow &remove = form_.add_action(kPageDelete, tr("Delete tab"));
        remove.danger = true;
        remove.description = tr("Its games go back to their shelves");
    }
}

const LabelEntry *SettingsPanel::label_entry(const std::string &id) const
{
    for (const LabelEntry &entry : label_entries_)
    {
        if (entry.id == id)
            return &entry;
    }
    return nullptr;
}

SettingsPanel::LabelLook SettingsPanel::label_look(const std::string &id,
                                                   const LibraryPrefs &prefs) const
{
    LabelLook look;
    if (const LabelEntry *entry = label_entry(id))
        look = {entry->text, entry->fill, entry->ink};
    if (const Label *own = prefs.label(id))
    {
        if (!own->text.empty())
            look.text = own->text;
        if (own->fill != kOwnColour)
            look.fill = own->fill;
        if (own->ink != kOwnColour)
            look.ink = own->ink;
    }
    return look;
}

void SettingsPanel::build_labels(const LibraryPrefs &prefs)
{
    form_.add_header(tr("Labels"));
    ui::FormRow &add = form_.add_action(kNewLabel, tr("New label"));
    add.chevron = true;
    add.description = tr("A label of your own: give it to any game from its menu (Label…)");
    label_rows_.clear();
    for (const LabelEntry &entry : label_entries_)
        label_rows_.push_back(entry.id);
    for (const Label &own : prefs.labels)
    {
        if (own.custom)
            label_rows_.push_back(own.id);
    }
    for (std::size_t i = 0; i < label_rows_.size(); ++i)
    {
        const std::string &id = label_rows_[i];
        const LabelEntry *entry = label_entry(id);
        const int row_id = kLabelRow + static_cast<int>(i);
        const LabelLook look = label_look(id, prefs);
        ui::FormRow &row = form_.add_action(row_id, entry != nullptr ? entry->name : look.text);
        row.key = "label:" + id;
        row.chevron = true;
        row.own_control = true;
        row.description = entry != nullptr ? tr("ORION's label: its text and colours")
                                           : tr("Your label: its text and colours");
        pills_.emplace_back(row_id, look);
    }
}

void SettingsPanel::build_label_page(const LibraryPrefs &prefs)
{
    const LabelEntry *entry = label_entry(label_page_);
    const Label *own = prefs.label(label_page_);
    const bool custom = entry == nullptr;
    const LabelLook look = label_look(label_page_, prefs);
    form_.add_header(tr("Labels") + "  ·  " + (custom ? look.text : entry->name));
    ui::FormRow &preview = form_.add_value(kLabelPreview, tr("Preview"), "");
    preview.own_control = true;
    preview.description = custom ? tr("On the covers of the games you give it")
                                 : tr("On the covers it is for, unless a game wears one of yours");
    pills_.emplace_back(kLabelPreview, look);
    ui::FormRow &text = form_.add_action(kLabelText, tr("Text"));
    text.chevron = true;
    text.text = look.text;
    text.description =
        custom ? tr("What the label says") : tr("What the label says; empty gives it ORION's back");
    // A colour row: the palette, ORION's own first for a built-in label, and
    // "Custom" for a colour set by hand in library.json, now or as the page
    // was opened.
    const Label worn = own != nullptr ? *own : Label();
    const auto add_colour = [&](int id, const std::string &label, std::uint32_t Label::*colour,
                                const std::string &description)
    {
        std::vector<std::string> names;
        if (!custom)
            names.push_back(tr("ORION's"));
        for (const Swatch &swatch : label_colours())
            names.push_back(tr(swatch.name));
        const int last = static_cast<int>(names.size());
        const int index = label_colour_index(worn.*colour, custom);
        if (index < 0 || label_colour_index(found_label_.*colour, custom) < 0)
            names.push_back(tr("Custom"));
        form_.add_choice(id, label, std::move(names), index < 0 ? last : index).description =
            description;
    };
    add_colour(kLabelFill, tr("Label colour"), &Label::fill, tr("The colour of the label itself"));
    add_colour(kLabelInk, tr("Text colour"), &Label::ink, tr("The colour of what it says"));
    if (custom)
    {
        ui::FormRow &remove = form_.add_action(kLabelDelete, tr("Delete label"));
        remove.danger = true;
        remove.description = tr("Games wearing it go back to ORION's label");
    }
    else if (own != nullptr)
        form_.add_action(kLabelReset, tr("Back to ORION's")).description =
            tr("Its own text and colours again");
}

SettingsPanel::Change SettingsPanel::edit_label_page(int id, LibraryPrefs *prefs)
{
    Label label;
    if (const Label *own = prefs->label(label_page_))
        label = *own;
    else
        label.id = label_page_;
    const bool custom = label.custom;
    switch (id)
    {
    case kLabelText:
        return Change::rename_label;
    case kLabelFill:
    case kLabelInk:
    {
        // ORION's own is the first choice of a built-in label's. "Custom",
        // past the palette, is the colour its page was opened with.
        const std::span<const Swatch> colours = label_colours();
        const int index = form_.choice_index(id) - (custom ? 0 : 1);
        std::uint32_t Label::*const colour = id == kLabelFill ? &Label::fill : &Label::ink;
        if (index < 0)
            label.*colour = kOwnColour;
        else if (index < static_cast<int>(colours.size()))
            label.*colour = colours[static_cast<std::size_t>(index)].first;
        else
            label.*colour = found_label_.*colour;
        prefs->set_label(label);
        return Change::prefs;
    }
    case kLabelReset:
        label.text.clear();
        label.fill = kOwnColour;
        label.ink = kOwnColour;
        prefs->set_label(label);
        // This row goes, and the one over it changes a colour when pressed.
        form_.focus_row(kLabelText);
        return Change::prefs;
    case kLabelDelete:
        prefs->remove_label(label_page_);
        label_page_.clear();
        return Change::prefs;
    default:
        return Change::none;
    }
}

const library::EmulatorApp *SettingsPanel::page_app() const
{
    return emulator_ != nullptr && !emulator_page_.empty() ? emulator_->app(emulator_page_)
                                                           : nullptr;
}

void SettingsPanel::build_emulators(const LibraryPrefs &prefs)
{
    form_.add_header(tr("Emulators"));
    form_.add_action(kScanEmulators, tr("Scan for emulators")).description =
        scan_status_.empty() ? tr("Finds the emulators on this console, and their games")
                             : scan_status_;
    for (std::size_t i = 0; emulator_ != nullptr && i < emulator_->apps.size(); ++i)
    {
        const library::EmulatorApp &app = emulator_->apps[i];
        ui::FormRow &row = form_.add_action(kEmulatorRow + static_cast<int>(i), app.name);
        row.key = "app:" + app.key;
        row.chevron = true;
        row.text = i18n::plural(app.games, "{0} game", "{0} games");
        std::string plays;
        for (const library::KnownEmulator &known : library::known_emulators())
        {
            if (app.key == known.key)
                plays = tr(known.plays);
        }
        row.description = app.starts_games
                              ? trf("{0}. ORION starts its games", {plays})
                              : trf("{0}. Its games open it; you pick the game there", {plays});
    }
    int missing = 0;
    for (const library::KnownEmulator &known : library::known_emulators())
    {
        if (emulator_ != nullptr && emulator_->app(known.key) != nullptr)
            continue;
        form_.add_value(kMissingRow + missing++, known.name, tr("Not installed")).description =
            trf("{0}. Install it, then scan", {tr(known.plays)});
    }

    form_.add_toggle(kAskPlayer, tr("Ask which emulator to use"), prefs.ask_player)
        .description = tr(
        "A game more than one emulator plays asks the first time; Options, Play with changes it");
    form_.add_toggle(kEveryVersion, tr("Every version of a game"), prefs.every_version)
        .description = tr("Bad dumps, hacks, translations and other regions as covers of their "
                          "own; off shows the best one");
    if (emulator_ == nullptr || emulator_->systems.empty())
        return;
    form_.add_header(tr("Systems"));
    for (std::size_t i = 0; i < emulator_->systems.size(); ++i)
    {
        const library::System &system = emulator_->systems[i];
        const std::string games = i18n::plural(system.games, "{0} game", "{0} games");
        ui::FormRow &shown = form_.add_toggle(kSystemRow + static_cast<int>(i),
                                              system.short_name + "  (" + games + ")",
                                              prefs.system_enabled(system.name));
        shown.key = "sys:" + system.name;
        shown.description = trf("{0}: on shows its tab", {system.name});
        if (system.cores.size() < 2)
            continue;
        std::vector<std::string> names;
        int chosen = 0;
        for (std::size_t c = 0; c < system.cores.size(); ++c)
        {
            std::string name = system.cores[c];
            for (const library::Core &core : emulator_->cores)
            {
                if (core.file == system.cores[c])
                    name = core.name;
            }
            names.push_back(std::move(name));
            if (system.cores[c] == prefs.system_core(system.name))
                chosen = static_cast<int>(c);
        }
        ui::FormRow &core =
            form_.add_choice(kCoreRow + static_cast<int>(i), trf("{0} core", {system.short_name}),
                             std::move(names), chosen);
        core.key = "core:" + system.name;
        core.description = trf("The RetroArch core {0} games start with", {system.short_name});
    }
}

void SettingsPanel::build_art(const LibraryPrefs &prefs)
{
    form_.add_header(tr("Box art"));
    form_.add_toggle(kArtAuto, tr("Find box art by itself"), prefs.auto_art).description =
        tr("When ORION starts, new games get covers from the internet");
    form_.add_action(kArtNow, tr("Find box art now")).description = art_text();
    form_.add_toggle(kCaseBacks, tr("Case backs and spines"), prefs.case_backs).description =
        tr("3D cases get their real back and spine from the internet where one is kept");
    if (prefs.case_backs)
        form_.add_action(kCaseBacksAgain, tr("Look for case backs again")).description =
            tr("Asks again for the games none was found for");
    if (!key_page_.empty())
        form_.add_value(kArtKeyPage, tr("Enter the key on a phone or PC"), key_page_).description =
            tr("Scan the code below, or open this address on the same network");
    ui::FormRow &grid = form_.add_action(kGridKey, tr("SteamGridDB key"));
    grid.text = grid_key_ ? tr("Set") : tr("Not set");
    grid.description =
        key_page_.empty()
            ? tr("Free at steamgriddb.com: your profile, Preferences, API. Or a line in "
                 "/data/orion/keys.txt")
            : tr("Free at steamgriddb.com: your profile, Preferences, API. Typing it here "
                 "works too");
    form_
        .add_choice(kGridShape, tr("SteamGridDB covers"), {tr("Portrait"), tr("Square")},
                    prefs.square_covers ? 1 : 0)
        .description = tr("Square suits tabs with square icons. Find other art… on a title "
                          "replaces a cover it already has");
    form_
        .add_value(kStateInfo, tr("Box art folder"),
                   chosen_art_folder(prefs, state_dir_, drives_root_))
        .description = tr("Chosen under Storage");
}

void SettingsPanel::build_emulator_page(const library::EmulatorApp &app, const LibraryPrefs &prefs)
{
    form_.add_header(tr("Emulators") + "  ·  " + app.name);
    form_.add_value(kAppInfo, tr("App"), app.title_id).description = app.root;
    form_.add_value(kAppStarts, tr("Games"), std::to_string(app.games)).description =
        app.starts_games ? trf("Cross on a game starts it in {0}", {app.name})
                         : trf("Cross on a game opens {0}; pick the game there", {app.name});

    form_.add_header(tr("Game folders"));
    ui::FormRow &add = form_.add_action(kAddRomFolder, tr("Add a game folder"));
    add.chevron = true;
    add.description =
        app.key == "retroarch"
            ? tr("A system's folder (roms/gba) or a folder of them (roms), under /data or /mnt")
            : tr("A folder of discs (and the folders in it), under /data or /mnt");
    for (std::size_t i = 0; i < prefs.rom_folders.size(); ++i)
    {
        const RomFolder &folder = prefs.rom_folders[i];
        if (folder_key(folder) != app.key)
            continue;
        ui::FormRow &row = form_.add_action(kRomFolderRow + static_cast<int>(i), folder.path);
        row.chevron = true;
        row.text = folder.system.empty() ? tr("Auto") : library::short_system_name(folder.system);
        row.description = tr("Yours: its games join their systems' tabs");
    }
    for (std::size_t i = 0; i < app.folders.size(); ++i)
        form_.add_value(kOwnFolderRow + static_cast<int>(i), app.folders[i], tr("Built in"))
            .description =
            app.key == "retroarch"
                ? tr("RetroArch's content, or a folder its playlists list games from: ORION lists "
                     "them too")
                : trf("Where {0} looks by itself; ORION looks there too", {app.name});
}

void SettingsPanel::browse(std::string path, const Look &look, const LibraryPrefs &prefs)
{
    browsing_ = true;
    browse_path_ = std::move(path);
    browse_folders_.clear();
    if (!browse_path_.empty())
    {
        for (const save::DirectoryEntry &entry : save::list_directory(browse_path_))
        {
            if (entry.directory && entry.name.front() != '.' &&
                !save::is_computers_own(entry.name) && browse_folders_.size() < 300)
                browse_folders_.push_back(entry.name);
        }
        sort_names(&browse_folders_);
    }
    build(look, prefs);
    layout();
    form_.set_focus(0);
    form_.enter();
}

// Up one folder; from a place itself (/mnt/usb0), back to the places.
void SettingsPanel::browse_up(const Look &look, const LibraryPrefs &prefs)
{
    const bool place = std::any_of(places_.begin(), places_.end(),
                                   [&](const auto &p) { return p.second == browse_path_; });
    const std::size_t slash = browse_path_.rfind('/');
    const std::string was = browse_path_;
    browse(place || slash == std::string::npos || slash == 0 ? std::string()
                                                             : browse_path_.substr(0, slash),
           look, prefs);
    // The focus lands on the folder just left.
    const std::string left = was.substr(was.rfind('/') + 1);
    for (std::size_t i = 0; i < browse_folders_.size(); ++i)
    {
        if (browse_folders_[i] == left)
            form_.focus_row(kBrowseRow + static_cast<int>(i));
    }
    for (std::size_t i = 0; browse_path_.empty() && i < places_.size(); ++i)
    {
        if (places_[i].second == was)
            form_.focus_row(kBrowseRow + static_cast<int>(i));
    }
}

void SettingsPanel::build_browser()
{
    const library::EmulatorApp *app = page_app();
    const std::string name = app != nullptr ? app->name : tr("the emulator");
    if (browse_path_.empty())
    {
        form_.add_header(tr("Add a game folder") + "  ·  " + name);
        int shown = 0;
        for (std::size_t i = 0; i < places_.size(); ++i)
        {
            struct stat info = {};
            if (::stat(places_[i].second.c_str(), &info) != 0 || !S_ISDIR(info.st_mode))
                continue;
            ui::FormRow &row = form_.add_action(kBrowseRow + static_cast<int>(i), places_[i].first);
            row.chevron = true;
            row.text = places_[i].second;
            row.description = tr("Open it and pick the folder your games are in");
            ++shown;
        }
        if (shown == 0)
            form_.add_value(kBrowseUp, tr("No drive found"), tr("Plug one in, or type a path"));
    }
    else
    {
        form_.add_header(tr("Add a game folder") + "  ·  " + browse_path_);
        form_.add_action(kBrowseUse, tr("Use this folder")).description =
            trf("Its games join {0}'s; the folders in it are looked in too", {name});
        ui::FormRow &up = form_.add_action(kBrowseUp, tr("Up one folder"));
        up.description = tr("Circle does the same");
        for (std::size_t i = 0; i < browse_folders_.size(); ++i)
        {
            ui::FormRow &row =
                form_.add_action(kBrowseRow + static_cast<int>(i), browse_folders_[i]);
            row.chevron = true;
            row.description = tr("Open it");
        }
        if (browse_folders_.empty())
            form_.add_value(kBrowseRow, tr("No folders in here"), "");
    }
    form_.add_action(kBrowseType, tr("Type a path instead")).description =
        tr("Any folder under /data or /mnt, with the keyboard");
}

void SettingsPanel::build_sound(const LibraryPrefs &prefs)
{
    form_.add_header(tr("Sound"));
    if (app_settings_ == nullptr)
        return;
    // 0..10, 0 said as Off.
    std::vector<std::string> levels = {tr("Off")};
    for (int i = 1; i <= 10; ++i)
        levels.push_back(std::to_string(i));
    form_
        .add_choice(kMusicVolume, tr("Music"), levels,
                    std::clamp(app_settings_->music_volume, 0, 10))
        .description = tr("The songs behind ORION; Off stops them");
    form_
        .add_choice(kSfxVolume, tr("Sound effects"), levels,
                    std::clamp(app_settings_->sfx_volume, 0, 10))
        .description = tr("Launching, saving, refusing");
    form_
        .add_choice(kUiVolume, tr("Menu sounds"), levels,
                    std::clamp(app_settings_->ui_volume, 0, 10))
        .description = tr("Moving the focus, opening and closing");
    form_.add_value(kNowPlaying, tr("Now playing"),
                    app_settings_->music_volume == 0 ? tr("Music is off")
                    : now_playing_.empty()           ? tr("Between songs")
                                                     : now_playing_);
    form_.add_toggle(kTitleMusic, tr("Title music"), prefs.title_music).description =
        tr("A focused game plays its own music, as on the home screen; yours from "
           "/data/orion/hover-music first");
    form_
        .add_choice(kTitleVolume, tr("Title music volume"), levels,
                    std::clamp(app_settings_->title_volume, 0, 10))
        .description = tr("How loud a focused game's own music plays, apart from the Music "
                          "volume");
    form_.add_action(kNextSong, tr("Next song")).description =
        tr("Your own songs join when ORION starts: .ogg files, 48 kHz, in the folder below");
    form_.add_value(kMusicFolder, tr("Your music"), "/data/orion/music");
}

void SettingsPanel::build_storage(const LibraryPrefs &prefs)
{
    if (!drives_.empty())
    {
        form_.add_header(tr("Drives"));
        for (std::size_t i = 0; i < drives_.size(); ++i)
        {
            const Drive &drive = drives_[i];
            // The count goes with the name: these rows take no focus, so a
            // description would never unfold.
            ui::FormRow &row =
                form_.add_value(kDriveRow + static_cast<int>(i),
                                drive_name(drive.path) + "  ·  " +
                                    i18n::plural(drive.titles, "{0} title", "{0} titles"),
                                "");
            row.own_control = true;
        }
    }
    form_.add_header(tr("Folders"));
    form_
        .add_choice(kArtFolder, tr("Box art folder"), i18n::tr_range(kArtPlaces, kArtPlaces + 4),
                    art_place(prefs.art_dir, drives_root_))
        .description = art_folder_text(prefs);
    const std::string backdrops = state_dir_ + "/backdrops";
    form_
        .add_value(kBackdropsInfo, tr("Game background copies"),
                   i18n::plural(backdrops_, "{0} picture", "{0} pictures"))
        .description = trf("{0}: the console's pictures for games that ship none", {backdrops});
    form_.add_action(kBackdropsAgain, tr("Copy them again")).description =
        tr("Asks the console for every missing picture once more");
    form_.add_value(kThemesInfo, tr("Your themes"), state_dir_ + "/themes").description =
        tr("Theme files you save, and ones you add by hand");
    form_.add_value(kStateInfo + 100, tr("Settings and play records"), state_dir_).description =
        tr("library.json, theme.json and the launch logs; the launch helper looks for them here");
}

void SettingsPanel::build_folder_page(const LibraryPrefs &prefs)
{
    const RomFolder &folder = prefs.rom_folders[static_cast<std::size_t>(folder_page_)];
    form_.add_header(tr("Game folders") + "  ·  " + folder.path);
    std::vector<std::string> names = {folder_key(folder) == "retroarch"
                                          ? tr("Auto (from the folder's name)")
                                          : tr("Auto (from each disc)")};
    int chosen = 0;
    if (emulator_ != nullptr)
    {
        const std::vector<std::string> systems =
            library::known_systems(*emulator_, folder_key(folder));
        for (std::size_t i = 0; i < systems.size(); ++i)
        {
            names.push_back(library::short_system_name(systems[i]));
            if (systems[i] == folder.system)
                chosen = static_cast<int>(i) + 1;
        }
    }
    form_.add_choice(kFolderSystem, tr("System"), std::move(names), chosen).description =
        tr("Auto reads gba, nds, ps2... from the folder's name, or from the folders inside it");
    ui::FormRow &remove = form_.add_action(kFolderRemove, tr("Remove this folder"));
    remove.danger = true;
    remove.description = tr("ORION stops listing its games; nothing on the drive is touched");
}

SettingsPanel::Change SettingsPanel::edit_folder_page(int id, LibraryPrefs *prefs)
{
    if (folder_page_ < 0 || folder_page_ >= static_cast<int>(prefs->rom_folders.size()))
        return Change::none;
    RomFolder &folder = prefs->rom_folders[static_cast<std::size_t>(folder_page_)];
    if (id == kFolderSystem)
    {
        const int index = form_.choice_index(kFolderSystem);
        const std::vector<std::string> systems =
            emulator_ != nullptr ? library::known_systems(*emulator_, folder_key(folder))
                                 : std::vector<std::string>();
        folder.system = index > 0 && index <= static_cast<int>(systems.size())
                            ? systems[static_cast<std::size_t>(index - 1)]
                            : std::string();
        return Change::folders;
    }
    if (id == kFolderRemove)
    {
        prefs->rom_folders.erase(prefs->rom_folders.begin() + folder_page_);
        folder_page_ = -1; // its page is gone: back to the emulator's
        return Change::folders;
    }
    return Change::none;
}

std::vector<std::string> SettingsPanel::theme_names() const
{
    std::vector<std::string> names;
    for (std::size_t i = 0; themes_ != nullptr && i < themes_->size(); ++i)
    {
        const ThemeFile &file = themes_->at(i);
        // The player's own themes say so.
        names.push_back(file.user ? trf("{0} (yours)", {file.name}) : file.name);
    }
    return names;
}

std::string SettingsPanel::focused_shared_theme() const
{
    if (!sheet_.is_open() || !in_rows_ || section_ != Section::appearance || !themes_page_)
        return {};
    const int index = form_.focus_id() - kSharedRow;
    return index >= 0 && index < static_cast<int>(shared_.size())
               ? shared_[static_cast<std::size_t>(index)].file
               : std::string();
}

void SettingsPanel::build_shared_themes(const Look &look)
{
    form_.add_header(tr("Appearance") + "  ·  " + tr("Themes players shared"));
    // With no list: looking, or why it could not, under the row that asks anew.
    if (shared_.empty())
        form_.add_action(kThemesAgain, tr("Look again")).description = shared_status_;
    for (std::size_t i = 0; i < shared_.size(); ++i)
    {
        const SharedTheme &theme = shared_[i];
        // Its id is its file's name: that is how one fetched before is known.
        // The one the library is trying on is not kept by that: find() gives
        // it, and it said "On this console" of every theme looked at.
        const std::string id = theme.file.substr(0, theme.file.size() - 6);
        const bool mine = themes_ != nullptr && themes_->kept(id);
        ui::FormRow &row = form_.add_action(kSharedRow + static_cast<int>(i), theme.name);
        row.text = look.base == id        ? tr("In use")
                   : mine                 ? tr("On this console")
                   : theme.author.empty() ? std::string()
                                          : trf("by {0}", {theme.author});
        row.description = theme.description;
    }
    if (!shared_.empty())
        form_.add_value(kThemesHow, tr("Try them on"), tr("Cross keeps one")).description =
            tr("The library beside this shows the theme in focus");
    form_.add_value(kThemesShare, tr("Share yours"), tr("On GitHub")).description = kThemesPage;
}

void SettingsPanel::find_colours(const Look &look)
{
    const auto found = std::find_if(found_looks_.begin(), found_looks_.end(),
                                    [&look](const Look &one) { return one.base == look.base; });
    if (found == found_looks_.end())
    {
        found_looks_.push_back(look);
        return;
    }
    for (const ColourRow &row : kColourRows)
    {
        if (swatch_index(row, look) < 0)
            wear(&*found, row, look);
    }
}

std::optional<Look> SettingsPanel::own_colours(int id, const std::string &base) const
{
    const ColourRow &row = *colour_row(id);
    for (const Look &found : found_looks_)
    {
        if (found.base == base && swatch_index(row, found) < 0)
            return found;
    }
    if (const ThemeFile *theme = themes_ != nullptr ? themes_->find(base) : nullptr)
    {
        if (const Look own = look_of(*theme); swatch_index(row, own) < 0)
            return own;
    }
    return std::nullopt;
}

void SettingsPanel::add_colours(int id, const Look &look)
{
    const ColourRow &row = *colour_row(id);
    std::vector<std::string> names;
    for (const Swatch &swatch : row.swatches())
        names.push_back(tr(swatch.name));
    const int custom = static_cast<int>(names.size());
    const int worn = swatch_index(row, look);
    if (worn < 0 || own_colours(id, look.base))
        names.push_back(tr("Custom"));
    form_.add_choice(id, tr(row.label), std::move(names), worn < 0 ? custom : worn).description =
        tr(row.description);
}

void SettingsPanel::build_appearance(const Look &look, const LibraryPrefs &prefs)
{
    if (themes_page_)
    {
        build_shared_themes(look);
        return;
    }
    find_colours(look);
    form_.add_header(tr("Appearance"));
    std::vector<std::string> style_names = theme_names();
    int base = 0;
    for (std::size_t i = 0; themes_ != nullptr && i < themes_->size(); ++i)
    {
        if (look.base == themes_->at(i).id)
            base = static_cast<int>(i);
    }
    if (style_names.empty())
        style_names.emplace_back("ORION");
    // The tab behind Settings can wear a theme of its own: chosen here, where
    // the preview shows it, as well as on its page under Tabs.
    if (const TabEntry *tab = tab_entry(current_tab_))
    {
        std::vector<std::string> themes = {tr("Same as every tab")};
        int theme = 0;
        const std::string chosen = prefs.tab_theme(current_tab_);
        const std::vector<std::string> names = theme_names();
        for (std::size_t i = 0; i < names.size(); ++i)
        {
            themes.push_back(names[i]);
            if (themes_ != nullptr && themes_->at(i).id == chosen)
                theme = static_cast<int>(i) + 1;
        }
        form_.add_choice(kTabTheme, trf("Theme for {0}", {tab->name}), std::move(themes), theme)
            .description = theme == 0 ? tr("Only this tab; it now wears the theme below")
                                      : tr("Only this tab; the rows below are every other tab's");
    }
    form_.add_choice(kBase, tr("Theme for every tab"), std::move(style_names), base).description =
        tr("Built in, or a theme file of yours; everything below adjusts it");
    ui::FormRow &browse = form_.add_action(kBrowseThemes, tr("Browse themes…"));
    browse.chevron = true;
    browse.description = tr("Themes players made and shared, fetched from ORION's GitHub");
    std::vector<std::string> background_names;
    int background = 0;
    for (std::size_t i = 0; i < backgrounds().size(); ++i)
    {
        background_names.push_back(tr(backgrounds()[i].name));
        if (backgrounds()[i].mode == look.background)
            background = static_cast<int>(i);
    }
    form_.add_choice(kBackground, tr("Background"), std::move(background_names), background)
        .description = tr("What moves behind the glass");
    add_colours(kSky, look);
    add_colours(kNebula, look);
    form_.add_slider(kClouds, tr("Clouds"), look.clouds * 100.0f, 0.0f, 200.0f, 10.0f).unit = " %";
    form_.add_toggle(kMotion, tr("Motion"), look.motion).description =
        tr("The sky drifts slowly; off holds it still");
    form_.add_toggle(kChristmas, tr("Christmas look"), prefs.christmas).description =
        tr("From December 1 to January 6: snow over the sky and a wreath on the start screen");
    add_colours(kGlass, look);
    form_.add_slider(kOpacity, tr("Glass opacity"), look.glass.a * 100.0f, 0.0f, 100.0f, 5.0f)
        .unit = " %";
    add_colours(kHighlight, look);
    add_colours(kAccent, look);
    form_.add_slider(kCorners, tr("Cover corners"), look.corners, 0.0f, 40.0f, 2.0f).unit = " px";
    form_
        .add_choice(kTabBar, tr("Tab bar"), {tr("Plain"), tr("Pills")},
                    look.chrome.tabs == TabStyle::plain ? 0 : 1)
        .description = tr("Plain text like the home screen, or pills on a frosted track");
    form_
        .add_choice(kFocusRing, tr("Focus ring"), {tr("Aurora"), tr("Theme")},
                    look.chrome.focus == FocusRing::aurora ? 0 : 1)
        .description = tr("A ring that drifts through the colours, or the theme's own");
    form_
        .add_choice(kBars, tr("Bottom bars"), {tr("None"), tr("Outline"), tr("Glass")},
                    look.chrome.plates == Plates::none      ? 0
                    : look.chrome.plates == Plates::outline ? 1
                                                            : 2)
        .description = tr("Behind the title details and button hints: nothing, a rim, or glass");
    form_.add_toggle(kBadges, tr("Category banners"), look.chrome.badges).description =
        tr("The system's name on each cover, and the header across the top of a case");
    form_.add_toggle(kRim, tr("Cover rim"), look.chrome.cover_rim).description =
        tr("A hairline of light around each cover");
    form_.add_toggle(kGameBackgrounds, tr("Game backgrounds"), prefs.game_backgrounds).description =
        tr("The focused game's home-screen picture fades in behind the library; off keeps the sky");
    form_.add_toggle(kBlurredCovers, tr("Blurred covers"), prefs.blurred_covers).description = tr(
        "For games with no picture of their own: their cover, blurred. Off keeps the sky for them");
    form_
        .add_slider(kBackgroundStrength, tr("Background strength"),
                    prefs.background_strength * 100.0f, 20.0f, 100.0f, 10.0f)
        .unit = " %";
    ui::FormRow &picture = form_.add_action(kOwnBackground, tr("Background picture"));
    picture.chevron = true;
    picture.text = own_background_ ? tr("Your picture") : tr("None");
    picture.description = tr("A PNG, JPEG or WebP of your own behind the library, in place of the "
                             "drawn sky; a GIF or WebP that moves plays over and over");
    if (own_background_)
    {
        form_
            .add_choice(
                kPictureEffect, tr("Effect over your picture"),
                i18n::tr_range(kPictureEffectNames, kPictureEffectNames + kPictureEffectCount),
                picture_effect_index(prefs.picture_effect))
            .description = tr("Snow, rain or fireflies drifting over your background picture");
        form_.add_action(kClearBackground, tr("Use the sky")).description =
            tr("Your picture goes; game backgrounds still show over the sky");
    }
    ui::FormRow &save = form_.add_action(kSaveTheme, tr("Save as new theme"));
    save.description =
        tr("Keeps this look as a theme file in /data/orion/themes, to reuse or share");
    save.chevron = true;
    form_.add_action(kRestore, tr("Restore the ORION look")).description =
        tr("Back to the galaxy glass ORION starts with, without your picture");
}

void SettingsPanel::set_art_status(std::string status)
{
    if (status == art_status_)
        return;
    art_status_ = std::move(status);
    if (section_ == Section::art)
    {
        if (ui::FormRow *row = form_.row(kArtNow))
            row->description = art_text();
    }
}

void SettingsPanel::set_art_move(std::string status)
{
    if (status == art_move_)
        return;
    art_move_ = std::move(status);
    if (section_ == Section::storage && !art_move_.empty())
    {
        if (ui::FormRow *row = form_.row(kArtFolder))
            row->description = art_move_;
    }
}

std::string SettingsPanel::art_folder_text(const LibraryPrefs &prefs) const
{
    if (!art_move_.empty())
        return art_move_;
    return trf("Looked in first, and where downloads go: {0}. Moving it copies what is there",
               {chosen_art_folder(prefs, state_dir_, drives_root_)});
}

std::string SettingsPanel::art_text() const
{
    return art_status_.empty() ? tr("Covers from the internet for games without one") : art_status_;
}

const TabEntry *SettingsPanel::tab_entry(const std::string &key) const
{
    for (const TabEntry &tab : tabs_)
    {
        if (tab.key == key)
            return &tab;
    }
    return nullptr;
}

const library::System *SettingsPanel::system_of(const std::string &key) const
{
    if (emulator_ == nullptr || key.rfind("sys:", 0) != 0)
        return nullptr;
    for (const library::System &system : emulator_->systems)
    {
        if (key.compare(4, std::string::npos, system.name) == 0)
            return &system;
    }
    return nullptr;
}

SettingsPanel::Change SettingsPanel::handle(const InputFrame &input, ui::Feedback &feedback,
                                            Look *look, LibraryPrefs *prefs)
{
    if (!sheet_.is_open())
        return Change::none;

    // L1 and R1 step through the sections from anywhere (and the jumps the
    // library takes for shelves, as the shelves do).
    const bool next = input.is_pressed(Action::page_next) || input.is_pressed(Action::jump_next);
    const bool previous =
        input.is_pressed(Action::page_prev) || input.is_pressed(Action::jump_prev);
    if (next || previous)
    {
        const auto at = std::find(sections_.begin(), sections_.end(), section_);
        const int index = static_cast<int>(at - sections_.begin()) + (next ? 1 : -1);
        if (index < 0 || index >= static_cast<int>(sections_.size()))
        {
            feedback.play(audio::Cue::error);
            return Change::none;
        }
        show(sections_[static_cast<std::size_t>(index)], *look, *prefs);
        if (in_rows_)
            enter_rows(true);
        feedback.play(audio::Cue::tab);
        return Change::none;
    }

    // The right stick looks down a section's rows from the rail too, without
    // going into them: about 1400 points a second at full tilt (handle runs
    // once a frame).
    if (std::fabs(input.stick2_y) > 0.0f)
        form_.scroll_by(input.stick2_y * 1400.0f / 60.0f);

    if (!in_rows_)
    {
        if (input.nav == Direction::right)
        {
            enter_rows(false);
            feedback.play(audio::Cue::focus);
            return Change::none;
        }
        const ui::Event event = nav_.handle(input, feedback);
        if (event == ui::Event::moved)
            show(sections_[static_cast<std::size_t>(nav_.focus())], *look, *prefs);
        else if (event == ui::Event::activated)
            enter_rows(false);
        else if (event == ui::Event::cancelled)
            close(feedback);
        return Change::none;
    }

    // In the rows: back (or left where it means nothing) goes out a level,
    // one for each press, however long it is held.
    const bool left_out =
        input.nav == Direction::left && !input.nav_repeat && !form_.uses_horizontal();
    if (input.is_pressed(Action::back) || left_out)
    {
        feedback.play(audio::Cue::back);
        if (browsing_ && !browse_path_.empty())
            browse_up(*look, *prefs);
        else if (browsing_)
        {
            browsing_ = false;
            build(*look, *prefs);
            layout();
            form_.focus_row(kAddRomFolder);
        }
        else if (folder_page_ >= 0)
        {
            const int was = folder_page_;
            folder_page_ = -1;
            build(*look, *prefs);
            layout();
            form_.focus_row(kRomFolderRow + was);
        }
        else if (!emulator_page_.empty())
        {
            const std::string was = emulator_page_;
            emulator_page_.clear();
            build(*look, *prefs);
            layout();
            for (std::size_t i = 0; emulator_ != nullptr && i < emulator_->apps.size(); ++i)
            {
                if (emulator_->apps[i].key == was)
                    form_.focus_row(kEmulatorRow + static_cast<int>(i));
            }
        }
        else if (themes_page_)
        {
            themes_page_ = false;
            build(*look, *prefs);
            layout();
            form_.focus_row(kBrowseThemes);
        }
        else if (!share_page_.empty())
        {
            const std::string was = share_page_;
            share_page_.clear();
            build(*look, *prefs);
            layout();
            for (std::size_t i = 0; i < shares_.size(); ++i)
            {
                if (shares_[i].id == was)
                    form_.focus_row(kShareRow + static_cast<int>(i));
            }
        }
        else if (!label_page_.empty())
        {
            const std::string was = label_page_;
            label_page_.clear();
            build(*look, *prefs);
            layout();
            for (std::size_t i = 0; i < label_rows_.size(); ++i)
            {
                if (label_rows_[i] == was)
                    form_.focus_row(kLabelRow + static_cast<int>(i));
            }
        }
        else if (!page_.empty())
        {
            const std::string was = page_;
            page_.clear();
            build(*look, *prefs);
            layout();
            for (std::size_t i = 0; i < tabs_.size(); ++i)
            {
                if (tabs_[i].key == was)
                    form_.focus_row(kTabRow + static_cast<int>(i));
            }
        }
        else
            leave_rows();
        return Change::none;
    }

    const ui::Event event = form_.handle(input, feedback);
    const int id = form_.changed_id();
    if (event == ui::Event::activated)
        return asks_first(id, *look, *prefs) ? Change::ask : activate(id, look, prefs);
    if (event != ui::Event::changed)
        return Change::none;

    if (id == kConsoleShare)
    {
        console_share_.on = form_.toggle_value(kConsoleShare);
        return Change::console_share;
    }
    if (section_ == Section::labels && !label_page_.empty())
        return edit_label_page(id, prefs);
    if (!page_.empty())
        return edit_tab_page(id, prefs);
    if (folder_page_ >= 0)
        return edit_folder_page(id, prefs);
    if (emulator_ != nullptr && id >= kSystemRow &&
        id < kSystemRow + static_cast<int>(emulator_->systems.size()))
    {
        const library::System &system =
            emulator_->systems[static_cast<std::size_t>(id - kSystemRow)];
        prefs->set_system_enabled(system.name, form_.toggle_value(id));
        return Change::prefs;
    }
    if (emulator_ != nullptr && id >= kCoreRow &&
        id < kCoreRow + static_cast<int>(emulator_->systems.size()))
    {
        const library::System &system = emulator_->systems[static_cast<std::size_t>(id - kCoreRow)];
        const int index = form_.choice_index(id);
        if (index >= 0 && index < static_cast<int>(system.cores.size()))
            prefs->set_system_core(system.name, system.cores[static_cast<std::size_t>(index)]);
        return Change::prefs;
    }
    switch (id)
    {
    case kLanguage:
    {
        const int index = form_.choice_index(kLanguage);
        if (index < 0 || index >= static_cast<int>(languages_.size()))
            return Change::none;
        prefs->language = languages_[static_cast<std::size_t>(index)].code;
        return Change::language;
    }
    case kSort:
        prefs->sort = kSortKeys[std::clamp(form_.choice_index(kSort), 0, kSortCount - 1)];
        return Change::prefs;
    case kAutoUpdate:
        prefs->auto_update = form_.toggle_value(kAutoUpdate);
        return Change::prefs;
    case kCheckUpdates:
        prefs->check_updates = form_.toggle_value(kCheckUpdates);
        return Change::prefs;
    case kView:
        prefs->view = kViewKeys[std::clamp(form_.choice_index(kView), 0, kViewCount - 1)];
        return Change::prefs;
    case kCasePictures:
        prefs->case_pictures = form_.toggle_value(kCasePictures);
        return Change::prefs;
    case kCases3d:
        prefs->cases_3d = form_.toggle_value(kCases3d);
        return Change::prefs;
    case kLaunchAnimation:
        prefs->launch_animation = form_.toggle_value(kLaunchAnimation);
        return Change::prefs;
    case kCaseBacks:
        prefs->case_backs = form_.toggle_value(kCaseBacks);
        refresh(*look, *prefs); // the action under it comes and goes
        return Change::prefs;
    case kGridShape:
        prefs->square_covers = form_.choice_index(kGridShape) == 1;
        return Change::prefs;
    case kTitleVolume:
        if (app_settings_ == nullptr)
            return Change::none;
        app_settings_->title_volume = std::clamp(form_.choice_index(kTitleVolume), 0, 10);
        return Change::sound;
    case kMusicVolume:
    case kSfxVolume:
    case kUiVolume:
    {
        if (app_settings_ == nullptr)
            return Change::none;
        const int level = std::clamp(form_.choice_index(id), 0, 10);
        (id == kMusicVolume ? app_settings_->music_volume
         : id == kSfxVolume ? app_settings_->sfx_volume
                            : app_settings_->ui_volume) = level;
        return Change::sound;
    }
    case kAutostart:
        prefs->autostart = form_.toggle_value(kAutostart);
        return Change::prefs;
    case kReopenAfterRest:
        prefs->reopen_after_rest = form_.toggle_value(kReopenAfterRest);
        return Change::prefs;
    case kTitleMusic:
        prefs->title_music = form_.toggle_value(kTitleMusic);
        return Change::prefs;
    case kAskPlayer:
        prefs->ask_player = form_.toggle_value(kAskPlayer);
        return Change::prefs;
    case kRommShow:
    {
        // The games are listed again, with RomM's as now asked.
        static constexpr const char *kShowKeys[] = {"missing", "off"};
        prefs->romm_show = kShowKeys[std::clamp(form_.choice_index(kRommShow), 0, 1)];
        return Change::scan_emulators;
    }
    case kEveryVersion:
        // The games are listed again, with or without the other versions.
        prefs->every_version = form_.toggle_value(kEveryVersion);
        return Change::scan_emulators;
    case kGroupSystems:
        prefs->group_systems = form_.toggle_value(kGroupSystems);
        return Change::prefs;
    case kFullScreen:
        prefs->full_screen = form_.toggle_value(kFullScreen);
        return Change::prefs;
    case kFullLayout:
        prefs->full_screen_layout =
            kFullLayoutKeys[std::clamp(form_.choice_index(kFullLayout), 0, kFullLayoutCount - 1)];
        return Change::prefs;
    case kContinueRow:
        prefs->continue_row = form_.toggle_value(kContinueRow);
        return Change::prefs;
    case kReopen:
        prefs->reopen_last_tab = form_.toggle_value(kReopen);
        return Change::prefs;
    case kLeaveShelf:
        prefs->moved_leave_shelf = form_.toggle_value(kLeaveShelf);
        return Change::prefs;
    case kArtAuto:
        prefs->auto_art = form_.toggle_value(kArtAuto);
        return Change::prefs;
    case kReturn:
        prefs->return_on_close = form_.toggle_value(kReturn);
        return Change::prefs;
    case kGameBackgrounds:
        prefs->game_backgrounds = form_.toggle_value(kGameBackgrounds);
        return Change::prefs;
    case kBlurredCovers:
        prefs->blurred_covers = form_.toggle_value(kBlurredCovers);
        return Change::prefs;
    case kBackgroundStrength:
        prefs->background_strength = form_.slider_value(kBackgroundStrength) / 100.0f;
        return Change::prefs;
    case kChristmas:
        prefs->christmas = form_.toggle_value(kChristmas);
        return Change::prefs;
    case kPictureEffect:
        prefs->picture_effect = kPictureEffects[std::clamp(form_.choice_index(kPictureEffect), 0,
                                                           kPictureEffectCount - 1)];
        return Change::prefs;
    case kArtFolder:
    {
        const int place = form_.choice_index(kArtFolder);
        if (place >= kArtPlaceCount)
            return Change::type_art_folder;
        if (art_place(prefs->art_dir, drives_root_) == kArtPlaceCount)
            own_art_dir_ = prefs->art_dir;
        prefs->art_dir = art_place_dir(place, drives_root_);
        return Change::art_folder; // the row says where when the page is made anew
    }
    default:
    {
        // The one Appearance row that is the tab's, kept in the prefs.
        if (id == kTabTheme)
        {
            const int index = form_.choice_index(kTabTheme);
            const bool own =
                themes_ != nullptr && index > 0 && index <= static_cast<int>(themes_->size());
            prefs->set_tab_theme(current_tab_,
                                 own ? themes_->at(static_cast<std::size_t>(index - 1)).id : "");
            refresh(*look, *prefs); // its description says which rows apply
            return Change::prefs;
        }
        return edit_appearance(id, look, *prefs);
    }
    }
}

// A tab the player has filled, the look they made, a copy that has run for an
// hour: no other press brings those back, so the first one only asks.
bool SettingsPanel::asks_first(int id, const Look &look, const LibraryPrefs &prefs)
{
    const ui::FormRow *row = form_.row(id);
    if (row == nullptr)
        return false;
    std::string name; // of what goes
    std::string title;
    std::string body = row->description + ".";
    std::string no = tr("Cancel");
    std::string yes = row->label;
    switch (id)
    {
    case kPageDelete:
        if (const TabEntry *tab = tab_entry(page_))
            name = tab->name;
        title = trf("Delete {0}?", {name});
        break;
    case kLabelDelete:
        name = label_look(label_page_, prefs).text;
        title = trf("Delete {0}?", {name});
        break;
    case kFolderRemove:
        if (folder_page_ >= 0 && folder_page_ < static_cast<int>(prefs.rom_folders.size()))
            name = prefs.rom_folders[static_cast<std::size_t>(folder_page_)].path;
        title = trf("Remove {0}?", {name});
        break;
    case kShareRemove:
        for (const Share &share : shares_)
        {
            if (share.id == share_page_)
                name = share_address(share);
        }
        title = trf("Remove {0}?", {name});
        break;
    case kStopInstall:
        name = installing_;
        title = trf("Stop installing {0}?", {name});
        no = tr("Keep installing");
        yes = tr("Stop installing");
        break;
    case kRestore:
    {
        const bool changed = themes_ != nullptr && !same_look(look, default_look(*themes_));
        if (!changed && !own_background_)
            return false; // it is ORION's look already
        const std::string keep = tr("Save as new theme");
        title = tr("Restore the ORION look?");
        body = !changed ? tr("Your background picture goes.")
               : own_background_
                   ? trf("The look you have now goes, and your background picture. “{0}” keeps "
                         "the look for later.",
                         {keep})
                   : trf("The look you have now goes. “{0}” keeps it for later.", {keep});
        break;
    }
    default:
        return false;
    }
    question_ = ui::DialogContent();
    question_.icon = ui::StatusKind::warning;
    question_.title = std::move(title);
    question_.title_name = std::move(name);
    question_.body = std::move(body);
    question_.buttons = {{std::move(no)}, {std::move(yes), ui::ButtonKind::primary, true}};
    asked_row_ = id;
    return true;
}

SettingsPanel::Change SettingsPanel::agree(Look *look, LibraryPrefs *prefs)
{
    // What was asked about may have gone by itself while the question was
    // open (an install that came to its end, and the next one began).
    const int id = std::exchange(asked_row_, 0);
    const std::string asked = question_.title;
    if (id == 0 || !asks_first(id, *look, *prefs) || question_.title != asked)
        return Change::none;
    asked_row_ = 0;
    return activate(id, look, prefs);
}

// What a press of a row does.
SettingsPanel::Change SettingsPanel::activate(int id, Look *look, LibraryPrefs *prefs)
{
    if (id == kSaveTheme)
        return Change::save_theme;
    if (id == kBrowseThemes)
    {
        themes_page_ = true;
        build(*look, *prefs);
        layout();
        form_.set_focus(0);
        form_.enter();
        return Change::browse_themes;
    }
    if (id == kThemesAgain)
        return Change::browse_themes;
    if (themes_page_ && id >= kSharedRow && id - kSharedRow < static_cast<int>(shared_.size()))
    {
        shared_file_ = shared_[static_cast<std::size_t>(id - kSharedRow)].file;
        return Change::get_theme;
    }
    if (id == kOwnBackground)
        return Change::choose_background;
    if (id == kClearBackground)
    {
        // This row goes with the picture. Left where it was, the cursor
        // would stand on Save as new theme, or on Restore.
        form_.focus_row(kOwnBackground);
        return Change::clear_background;
    }
    if (id == kRestore && themes_ != nullptr)
    {
        *look = default_look(*themes_);
        prefs->picture_effect = kPictureEffects[0];
        refresh(*look, *prefs);
        return Change::restore_look;
    }
    if (id == kNewTab)
        return Change::new_tab;
    if (id == kNewLabel)
        return Change::new_label;
    if (section_ == Section::labels && label_page_.empty() && id >= kLabelRow &&
        id - kLabelRow < static_cast<int>(label_rows_.size()))
    {
        label_page_ = label_rows_[static_cast<std::size_t>(id - kLabelRow)];
        const Label *own = prefs->label(label_page_);
        found_label_ = own != nullptr ? *own : Label();
        build(*look, *prefs);
        layout();
        form_.set_focus(0);
        form_.enter();
        return Change::none;
    }
    if (section_ == Section::labels && !label_page_.empty())
    {
        const auto was = std::find(label_rows_.begin(), label_rows_.end(), label_page_);
        const int at = static_cast<int>(was - label_rows_.begin());
        const Change change = edit_label_page(id, prefs);
        if (change == Change::prefs && label_page_.empty())
        {
            build(*look, *prefs); // deleted: the list again, where it was
            layout();
            form_.focus_row(kLabelRow + std::min(at, static_cast<int>(label_rows_.size()) - 1));
        }
        return change;
    }
    if (id == kArtNow)
        return Change::fetch_art;
    if (id == kCaseBacksAgain)
        return Change::fetch_backs;
    if (id == kGridKey)
        return Change::type_grid_key;
    if (id == kAddRomFolder)
    {
        browse("", *look, *prefs);
        return Change::none;
    }
    if (browsing_)
    {
        if (id == kBrowseUse)
        {
            browsing_ = false;
            build(*look, *prefs);
            layout();
            form_.focus_row(kAddRomFolder);
            return Change::add_folder;
        }
        if (id == kBrowseUp)
        {
            browse_up(*look, *prefs);
            return Change::none;
        }
        if (id == kBrowseType)
        {
            browsing_ = false;
            build(*look, *prefs);
            layout();
            form_.focus_row(kAddRomFolder);
            return Change::add_rom_folder;
        }
        const int index = id - kBrowseRow;
        if (browse_path_.empty() && index >= 0 && index < static_cast<int>(places_.size()))
            browse(places_[static_cast<std::size_t>(index)].second, *look, *prefs);
        else if (index >= 0 && index < static_cast<int>(browse_folders_.size()))
            browse(browse_path_ + "/" + browse_folders_[static_cast<std::size_t>(index)], *look,
                   *prefs);
        return Change::none;
    }
    if (id == kBackdropsAgain)
        return Change::copy_backdrops;
    if (id == kNextSong)
        return Change::skip_song;
    if (id == kRunSetup)
        return Change::run_setup;
    if (id == kUpdateNow)
        return Change::check_updates;
    if (id == kWhatsNew)
        return Change::whats_new;
    if (id == kInstallUpdate)
        return Change::install_update;
    if (id == kScanEmulators)
        return Change::scan_emulators;
    if (id == kRommServer)
        return Change::type_romm_url;
    if (id == kRommPair)
        return Change::type_romm_code;
    if (id == kRommSync)
        return Change::romm_sync;
    if (id == kRommBrowse)
        return Change::romm_browse;
    if (id == kAddShare)
        return Change::add_share;
    if (id == kScanShares)
        return Change::scan_shares;
    if (id == kShareRemove && !share_page_.empty())
        return Change::remove_share;
    if (id == kFindShares)
        return Change::find_shares;
    if (id == kShareInstall && !share_page_.empty())
        return Change::install_game;
    if (id == kStopInstall)
        return Change::stop_install;
    if (id == kConsoleShareUser)
        return Change::type_console_user;
    if (id == kConsoleSharePassword)
        return Change::type_console_password;
    if (section_ == Section::network && id >= kShareRow &&
        id - kShareRow < static_cast<int>(shares_.size()))
    {
        share_page_ = shares_[static_cast<std::size_t>(id - kShareRow)].id;
        build(*look, *prefs);
        layout();
        form_.set_focus(0);
        form_.enter();
        return Change::none;
    }
    if (emulator_ != nullptr && id >= kEmulatorRow &&
        id - kEmulatorRow < static_cast<int>(emulator_->apps.size()))
    {
        emulator_page_ = emulator_->apps[static_cast<std::size_t>(id - kEmulatorRow)].key;
        build(*look, *prefs);
        layout();
        form_.set_focus(0);
        form_.enter();
        return Change::none;
    }
    if (id >= kRomFolderRow && id - kRomFolderRow < static_cast<int>(prefs->rom_folders.size()))
    {
        folder_page_ = id - kRomFolderRow;
        build(*look, *prefs);
        layout();
        form_.set_focus(0);
        form_.enter();
        return Change::none;
    }
    if (folder_page_ >= 0)
    {
        const int was = folder_page_;
        const Change change = edit_folder_page(id, prefs);
        if (folder_page_ < 0)
        {
            // Removed: the emulator's page, at the folder that took its place,
            // or the one before. The other emulators' are not on it.
            build(*look, *prefs);
            layout();
            form_.focus_row(kAddRomFolder);
            int at = -1;
            for (int i = 0; i < static_cast<int>(prefs->rom_folders.size()) && at < was; ++i)
            {
                if (form_.row(kRomFolderRow + i) != nullptr)
                    at = i;
            }
            form_.focus_row(kRomFolderRow + at);
        }
        return change;
    }
    if (id >= kTabRow && id - kTabRow < static_cast<int>(tabs_.size()))
    {
        page_ = tabs_[static_cast<std::size_t>(id - kTabRow)].key;
        build(*look, *prefs);
        layout();
        form_.set_focus(0);
        form_.enter();
        return Change::none;
    }
    if (!page_.empty())
    {
        const auto was = std::find_if(tabs_.begin(), tabs_.end(),
                                      [&](const TabEntry &tab) { return tab.key == page_; });
        const int at = static_cast<int>(was - tabs_.begin());
        const Change change = edit_tab_page(id, prefs);
        if (page_.empty())
        {
            build(*look, *prefs); // deleted: the list again, where it was
            layout();
            form_.focus_row(kTabRow + at);
        }
        return change;
    }
    return Change::none;
}

SettingsPanel::Change SettingsPanel::edit_tab_page(int id, LibraryPrefs *prefs)
{
    const library::System *system = system_of(page_);
    const std::string custom = page_.rfind("tab:", 0) == 0 ? page_.substr(4) : std::string();
    switch (id)
    {
    case kPageShow:
        if (system != nullptr)
            prefs->set_system_enabled(system->name, form_.toggle_value(kPageShow));
        else
            prefs->set_tab_hidden(page_, !form_.toggle_value(kPageShow));
        return Change::prefs;
    case kPageTheme:
    {
        const int index = form_.choice_index(kPageTheme);
        const bool own =
            themes_ != nullptr && index > 0 && index <= static_cast<int>(themes_->size());
        prefs->set_tab_theme(page_, own ? themes_->at(static_cast<std::size_t>(index - 1)).id : "");
        return Change::prefs;
    }
    case kPageCover:
        prefs->set_tab_cover(
            page_, static_cast<CoverShape>(std::clamp(form_.choice_index(kPageCover), 0, 3)));
        return Change::prefs;
    case kPageSort:
    {
        const int index = form_.choice_index(kPageSort);
        prefs->set_tab_sort(page_, index <= 0 ? std::string()
                                              : kSortKeys[std::min(index - 1, kSortCount - 1)]);
        return Change::prefs;
    }
    case kPageParent:
    {
        const int index = form_.choice_index(kPageParent);
        return prefs->set_tab_parent(page_,
                                     index > 0 && index < static_cast<int>(tab_parent_keys_.size())
                                         ? tab_parent_keys_[static_cast<std::size_t>(index)]
                                         : std::string())
                   ? Change::prefs
                   : Change::none;
    }
    case kPageLabel:
    {
        const int index = form_.choice_index(kPageLabel);
        prefs->set_tab_label(page_, index > 0 && index < static_cast<int>(tab_label_ids_.size())
                                        ? tab_label_ids_[static_cast<std::size_t>(index)]
                                        : std::string());
        return Change::prefs;
    }
    case kPageView:
    {
        const int index = form_.choice_index(kPageView);
        prefs->set_tab_view(page_, index <= 0 ? std::string()
                                              : kViewKeys[std::min(index - 1, kViewCount - 1)]);
        return Change::prefs;
    }
    case kPageCore:
        if (system != nullptr)
        {
            const int index = form_.choice_index(kPageCore);
            if (index >= 0 && index < static_cast<int>(system->cores.size()))
                prefs->set_system_core(system->name,
                                       system->cores[static_cast<std::size_t>(index)]);
        }
        return Change::prefs;
    case kPageRename:
        // The player's own tab by its id, a built-in one by its key.
        tab_id_ = custom.empty() ? page_ : custom;
        return Change::rename_tab;
    case kPageLeft:
    case kPageRight:
    {
        std::vector<std::string> keys;
        keys.reserve(tabs_.size());
        for (const TabEntry &tab : tabs_)
            keys.push_back(tab.key);
        return prefs->move_tab_key(page_, id == kPageLeft ? -1 : 1, keys) ? Change::prefs
                                                                          : Change::none;
    }
    case kPageNewInside:
        tab_id_ = page_; // the tab it goes inside, by its key
        return Change::new_sub_tab;
    case kPageDelete:
        if (custom.empty() || !prefs->remove_tab(custom))
            return Change::none;
        page_.clear(); // its page is gone: back to the list
        return Change::prefs;
    default:
        return Change::none;
    }
}

SettingsPanel::Change SettingsPanel::edit_appearance(int id, Look *look, const LibraryPrefs &prefs)
{
    switch (id)
    {
    case kBase:
    {
        if (themes_ == nullptr || themes_->size() == 0)
            return Change::none;
        const int index =
            std::clamp(form_.choice_index(kBase), 0, static_cast<int>(themes_->size()) - 1);
        *look = left_looks_.turn_to(*look, themes_->at(static_cast<std::size_t>(index)));
        refresh(*look, prefs); // every appearance row starts over, or is as it was left
        return Change::look;
    }
    case kBackground:
        look->background = backgrounds()[static_cast<std::size_t>(std::clamp(
                                             form_.choice_index(kBackground), 0,
                                             static_cast<int>(backgrounds().size()) - 1))]
                               .mode;
        return Change::look;
    case kSky:
    case kNebula:
    case kGlass:
    case kHighlight:
    case kAccent:
    {
        const ColourRow &row = *colour_row(id);
        const std::span<const Swatch> swatches = row.swatches();
        const auto index = static_cast<std::size_t>(std::max(0, form_.choice_index(id)));
        if (index < swatches.size())
            wear(look, row, Color::rgb(swatches[index].first), Color::rgb(swatches[index].second));
        else if (const std::optional<Look> own = own_colours(id, look->base))
            wear(look, row, *own);
        return Change::look;
    }
    case kClouds:
        look->clouds = form_.slider_value(kClouds) / 100.0f;
        return Change::look;
    case kMotion:
        look->motion = form_.toggle_value(kMotion);
        return Change::look;
    case kOpacity:
        look->glass.a = form_.slider_value(kOpacity) / 100.0f;
        return Change::look;
    case kCorners:
        look->corners = form_.slider_value(kCorners);
        return Change::look;
    case kTabBar:
        look->chrome.tabs = form_.choice_index(kTabBar) == 0 ? TabStyle::plain : TabStyle::pills;
        return Change::look;
    case kFocusRing:
        look->chrome.focus =
            form_.choice_index(kFocusRing) == 0 ? FocusRing::aurora : FocusRing::theme;
        return Change::look;
    case kBars:
        look->chrome.plates = form_.choice_index(kBars) == 0   ? Plates::none
                              : form_.choice_index(kBars) == 1 ? Plates::outline
                                                               : Plates::glass;
        return Change::look;
    case kBadges:
        look->chrome.badges = form_.toggle_value(kBadges);
        return Change::look;
    case kRim:
        look->chrome.cover_rim = form_.toggle_value(kRim);
        return Change::look;
    default:
        return Change::none;
    }
}

void SettingsPanel::update(float dt)
{
    // Wide enough for the rows and their values, and no wider: the rest of
    // the screen is the preview.
    constexpr float kPanel = 820.0f;
    width_.target = previewing() ? kPanel : gfx::kVirtualWidth;
    if (sheet_.style.reduced_motion || !sheet_.visible())
        width_.snap(width_.target);
    else
        width_.update(dt, 14.0f);
    const float wide =
        std::clamp((width_.value - kPanel) / (gfx::kVirtualWidth - kPanel), 0.0f, 1.0f);
    if (sheet_.style.size != width_.value || wide != wide_)
    {
        sheet_.style.size = width_.value;
        // No veil over what is being previewed.
        sheet_.style.scrim = 0.35f * wide;
        wide_ = wide;
        layout();
    }
    sheet_.update(dt);
    nav_.update(dt);
    form_.update(dt);
}

void SettingsPanel::draw_content(ui::Canvas &canvas, float opacity) const
{
    (void)opacity;
    if (wide_ > 0.01f)
    {
        canvas.list.push_opacity(wide_);
        nav_.draw(canvas);
        canvas.list.pop_opacity();
    }
    form_.draw(canvas);
    draw_key_code(canvas);
    // What the buttons do here, under the rows.
    const ui::Theme &theme = form_.style.theme;
    ui::GlyphStyle glyphs = ui::GlyphStyle::frosted(theme.text, ui::solid_surface(theme));
    glyphs.label = theme.text_muted;
    // Hints hold pointers: their words live until the hints are drawn.
    const std::string sections = tr("Sections");
    const std::string select = tr("Select");
    const std::string back = in_rows_ ? tr("Back") : tr("Close");
    const ui::Hint hints[] = {
        {ui::Button::l1, sections.c_str(), ui::Button::r1},
        {ui::Button::cross, select.c_str()},
        {ui::Button::circle, back.c_str()},
    };
    ui::HintLayout layout;
    layout.size = 38.0f;
    layout.text_size = 22.0f;
    const gfx::Rect area = sheet_.content_rect();
    layout.cy = area.y + area.h - 26.0f;
    ui::draw_hints(canvas.list, canvas.fonts, glyphs, hints, 3, area.x + area.w, true, layout);
}

// Box art and RomM: the key page's address as a QR code, on a white card a
// phone reads from across the room (dark on light, a quiet margin of four
// modules), at the foot of the rows, with what it is for beside it.
void SettingsPanel::draw_key_code(ui::Canvas &canvas) const
{
    const bool art = section_ == Section::art;
    const bool logs = section_ == Section::about;
    const bool network = section_ == Section::network;
    const QrCode &code = logs ? logs_qr_ : art ? key_qr_ : network ? smb_qr_ : romm_qr_;
    if ((!art && !logs && !network && section_ != Section::romm) || code.size == 0 ||
        wide_ < 0.5f || (network && !share_page_.empty()))
        return;
    const gfx::Rect &rows = form_.bounds();
    const int span = code.size + 8;
    const float module = std::floor((kCodeRoom - 24.0f) / static_cast<float>(span));
    const float side = module * static_cast<float>(span);
    const gfx::Rect card{rows.x + 4.0f, rows.y + rows.h + 12.0f, side, side};
    gfx::DrawList &list = canvas.list;
    list.rounded_rect(card, 14.0f, Color::rgb(0xffffff));
    // A row's dark modules side by side are one rectangle: a few hundred
    // shapes at most.
    for (int y = 0; y < code.size; ++y)
    {
        int x = 0;
        while (x < code.size)
        {
            if (!code.dark(x, y))
            {
                ++x;
                continue;
            }
            const int start = x;
            while (x < code.size && code.dark(x, y))
                ++x;
            list.rounded_rect({card.x + module * static_cast<float>(start + 4),
                               card.y + module * static_cast<float>(y + 4),
                               module * static_cast<float>(x - start), module},
                              0.0f, Color::rgb(0x000000));
        }
    }
    const ui::Theme &theme = form_.style.theme;
    ui::Painter paint(canvas.list, canvas.fonts, theme, canvas.glass);
    const float left = card.x + card.w + 36.0f;
    const std::string heading = logs      ? tr("Scan to download ORION's logs")
                                : art     ? tr("Scan to enter your SteamGridDB key")
                                : network ? tr("Scan to add a network drive")
                                          : tr("Scan to enter RomM's address and pairing code");
    const std::string note =
        logs      ? tr("Attach the file to your report on GitHub: no keys or tokens are in it")
        : art     ? tr("No key yet? It is free at steamgriddb.com: your profile, Preferences, API")
        : network ? tr("Its address (\\\\nas\\games), user name and password")
                  : tr("RomM shows a pairing code under your profile, Client tokens");
    paint.label(heading, left, card.y + 52.0f, 28.0f, theme.text);
    // Read off the screen and typed elsewhere: as clear as small text has to be.
    paint.label(logs ? key_page_ + "/logs" : key_page_, left, card.y + 100.0f, 25.0f,
                ui::readable(theme.accent, ui::solid_surface(theme), 4.5f));
    paint.label(note, left, card.y + 150.0f, 21.0f, theme.text_muted);
    paint.label(tr("The phone or PC must be on the same network as the console"), left,
                card.y + 186.0f, 21.0f, theme.text_muted);
}

void SettingsPanel::draw(ui::Canvas &canvas) const
{
    sheet_.draw(canvas);
}

} // namespace hui::orion
