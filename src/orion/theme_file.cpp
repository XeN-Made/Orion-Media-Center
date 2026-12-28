// ORION Media Center - ORION theme files: a whole look as one JSON or .theme document.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/theme_file.hpp"

#include "core/save_file.hpp"
#include "library/json.hpp"
#include "orion/look.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace hui::orion
{

namespace
{

using gfx::Color;

constexpr std::size_t kMaxThemeFile = 256u << 10;
constexpr std::size_t kMaxThemes = 128;
constexpr const char *kTooMany = "ORION keeps at most 128 themes";

constexpr const char *kStyles[] = {"flat",  "soft",    "hard", "neumorphic", "bevel", "gloss",
                                   "glass", "outline", "glow", "pixel",      "sketch"};
constexpr const char *kCorners[] = {"round", "chamfer", "pixel"};
constexpr const char *kFonts[] = {"regular", "semibold", "display", "mono", "pixel", "hand"};
constexpr const char *kSounds[] = {"paper", "glass"};
constexpr const char *kTabStyles[] = {"pills", "plain"};
constexpr const char *kFocusRings[] = {"theme", "aurora"};
constexpr const char *kPlates[] = {"glass", "outline", "none"};

// The palette keys and the Theme members they fill.
struct PaletteKey
{
    const char *key;
    Color ui::Theme::*member;
};
constexpr PaletteKey kPalette[] = {
    {"surface", &ui::Theme::surface},     {"surface_high", &ui::Theme::surface_high},
    {"text", &ui::Theme::text},           {"text_muted", &ui::Theme::text_muted},
    {"primary", &ui::Theme::primary},     {"on_primary", &ui::Theme::on_primary},
    {"secondary", &ui::Theme::secondary}, {"on_secondary", &ui::Theme::on_secondary},
    {"accent", &ui::Theme::accent},       {"outline", &ui::Theme::outline},
    {"focus", &ui::Theme::focus},         {"shadow", &ui::Theme::shadow},
    {"light", &ui::Theme::light},         {"danger", &ui::Theme::danger},
    {"success", &ui::Theme::success},     {"warning", &ui::Theme::warning},
};

template <std::size_t N> int index_of(const char *const (&names)[N], const std::string &name)
{
    for (std::size_t i = 0; i < N; ++i)
    {
        if (name == names[i])
            return static_cast<int>(i);
    }
    return -1;
}

// "#rrggbb" or "#rrggbbaa".
bool parse_colour(std::string_view text, Color *colour)
{
    if (!text.empty() && text.front() == '#')
        text.remove_prefix(1);
    if (text.size() != 6 && text.size() != 8)
        return false;
    std::uint32_t value = 0;
    for (char c : text)
    {
        value <<= 4;
        if (c >= '0' && c <= '9')
            value |= static_cast<std::uint32_t>(c - '0');
        else if (c >= 'a' && c <= 'f')
            value |= static_cast<std::uint32_t>(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F')
            value |= static_cast<std::uint32_t>(c - 'A' + 10);
        else
            return false;
    }
    *colour = text.size() == 6 ? Color::rgb(value)
                               : Color::rgb(value >> 8, static_cast<float>(value & 0xff) / 255.0f);
    return true;
}

std::string colour_text(Color colour)
{
    const auto byte = [](float v)
    { return static_cast<unsigned>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)); };
    char text[12];
    if (byte(colour.a) == 255)
        std::snprintf(text, sizeof(text), "\"#%02x%02x%02x\"", byte(colour.r), byte(colour.g),
                      byte(colour.b));
    else
        std::snprintf(text, sizeof(text), "\"#%02x%02x%02x%02x\"", byte(colour.r), byte(colour.g),
                      byte(colour.b), byte(colour.a));
    return text;
}

std::string number_text(float value)
{
    char text[32];
    std::snprintf(text, sizeof(text), "%g", static_cast<double>(value));
    return text;
}

void read_colour(const json::Value &section, const char *key, Color *colour)
{
    Color parsed;
    if (parse_colour(section[key].string_or(""), &parsed))
        *colour = parsed;
}

void read_number(const json::Value &section, const char *key, float lo, float hi, float *value)
{
    if (section[key].is_number())
        *value = std::clamp(static_cast<float>(section[key].number_or(*value)), lo, hi);
}

void read_bool(const json::Value &section, const char *key, bool *value)
{
    *value = section[key].bool_or(*value);
}

bool valid_id(std::string_view id)
{
    return !id.empty() && id.size() <= 40 &&
           std::all_of(id.begin(), id.end(),
                       [](char c) {
                           return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' ||
                                  c == '_';
                       });
}

gfx::BackdropMode background_of(const std::string &name, gfx::BackdropMode fallback)
{
    if (name == "none")
        return gfx::BackdropMode::none;
    for (const Background &kind : backgrounds())
    {
        if (name == kind.id)
            return kind.mode;
    }
    // The renderer's own names are accepted too.
    if (name == "stars")
        return gfx::BackdropMode::stars;
    if (name == "grid")
        return gfx::BackdropMode::grid;
    return fallback;
}

const char *background_name(gfx::BackdropMode mode)
{
    return mode == gfx::BackdropMode::none ? "none" : background_id(mode);
}

const ui::Theme &kit_theme(std::string_view id)
{
    for (const ui::Theme &theme : ui::themes())
    {
        if (id == theme.id)
            return theme;
    }
    for (const ui::Theme &theme : ui::themes())
    {
        if (std::strcmp(theme.id, "orion") == 0)
            return theme;
    }
    return ui::themes()[0];
}

} // namespace

Chrome orion_chrome()
{
    Chrome chrome;
    chrome.tabs = TabStyle::plain;
    chrome.focus = FocusRing::aurora;
    chrome.plates = Plates::none;
    chrome.badges = true;
    chrome.cover_rim = false;
    return chrome;
}

void ThemeFile::bind()
{
    theme.id = id.c_str();
    theme.name = name.c_str();
    theme.family = family.c_str();
    theme.summary = description.c_str();
}

ThemeFile from_kit(const ui::Theme &theme)
{
    ThemeFile file;
    file.id = theme.id;
    file.name = theme.name;
    file.family = theme.family != nullptr ? theme.family : "";
    file.description = theme.summary != nullptr ? theme.summary : "";
    file.author = "ORION";
    file.theme = theme;
    if (file.id == "orion")
        file.chrome = orion_chrome();
    file.bind();
    return file;
}

bool parse_theme(std::string_view text, const ThemeResolver &resolve, ThemeFile *out,
                 std::string *error)
{
    const auto fail = [&](std::string why)
    {
        if (error != nullptr)
            *error = std::move(why);
        return false;
    };
    json::Value root;
    std::string json_error;
    if (!json::parse(text, &root, &json_error))
        return fail("not JSON: " + json_error);
    if (!root.is_object())
        return fail("not a JSON object");
    const std::string format = root["format"].string_or("orion-theme");
    if (format != "orion-theme")
        return fail("format is \"" + format + "\", not \"orion-theme\"");
    if (root["version"].number_or(1.0) > 1.0)
        return fail("made for a newer ORION (version " +
                    std::to_string(root["version"].count_or(0)) + ")");
    const std::string id = root["id"].string_or("");
    if (!valid_id(id))
        return fail("\"id\" must be 1-40 lowercase letters, digits, '-' or '_'");
    const std::string name = root["name"].string_or("");
    if (name.empty() || name.size() > 40)
        return fail("\"name\" must be 1-40 characters");

    // Start from what it extends: a loaded theme, a kit theme, or ORION.
    const std::string extends = root["extends"].string_or("orion");
    ThemeFile file;
    const ThemeFile *base = resolve ? resolve(extends) : nullptr;
    if (base != nullptr)
        file = *base;
    else
        file = from_kit(kit_theme(extends));
    file.id = id;
    file.name = name;
    file.author = root["author"].string_or("");
    file.description = root["description"].string_or(file.description);
    file.family = root["family"].string_or(file.family);
    file.path.clear();
    file.user = false;
    ui::Theme &t = file.theme;

    const json::Value &page = root["page"];
    t.backdrop.mode = background_of(page["background"].string_or(""), t.backdrop.mode);
    for (std::size_t i = 0; i < 4 && i < page["colors"].size(); ++i)
        parse_colour(page["colors"][i].string_or(""), &t.backdrop.colors[i]);
    for (std::size_t i = 0; i < 4 && i < page["params"].size(); ++i)
        t.backdrop.params[i] =
            static_cast<float>(page["params"][i].number_or(t.backdrop.params[i]));
    read_colour(page, "color", &t.page);
    read_colour(page, "text", &t.page_text);
    read_colour(page, "text_muted", &t.page_text_muted);

    const json::Value &palette = root["palette"];
    for (const PaletteKey &key : kPalette)
        read_colour(palette, key.key, &(t.*key.member));

    const json::Value &shape = root["shape"];
    if (const int style = index_of(kStyles, shape["style"].string_or("")); style >= 0)
        t.style = static_cast<ui::SurfaceStyle>(style);
    if (const int corner = index_of(kCorners, shape["corner"].string_or("")); corner >= 0)
        t.corner = static_cast<ui::Corner>(corner);
    read_number(shape, "radius", 0.0f, 200.0f, &t.radius);
    read_number(shape, "radius_card", 0.0f, 120.0f, &t.radius_card);
    read_number(shape, "border", 0.0f, 12.0f, &t.border);
    read_number(shape, "button_border", -1.0f, 12.0f, &t.button_border);
    read_bool(shape, "pill_chips", &t.pill_chips);
    read_bool(shape, "pill_switches", &t.pill_switches);
    read_number(shape, "shadow_offset", 0.0f, 40.0f, &t.shadow_offset);
    read_number(shape, "shadow_blur", 0.0f, 120.0f, &t.shadow_blur);
    read_number(shape, "focus_width", 0.0f, 12.0f, &t.focus_width);
    read_number(shape, "focus_gap", 0.0f, 20.0f, &t.focus_gap);
    read_bool(shape, "underline_fields", &t.underline_fields);

    const json::Value &type = root["type"];
    if (const int heading = index_of(kFonts, type["heading"].string_or("")); heading >= 0)
        t.heading = static_cast<ui::FontRole>(heading);
    if (const int label = index_of(kFonts, type["label"].string_or("")); label >= 0)
        t.label = static_cast<ui::FontRole>(label);
    read_bool(type, "caps", &t.caps);
    read_number(type, "tracking", 0.0f, 12.0f, &t.tracking);

    const json::Value &motion = root["motion"];
    read_number(motion, "omega", 1.0f, 120.0f, &t.omega);
    read_number(motion, "damping", 0.1f, 1.0f, &t.damping);
    if (const int sounds = index_of(kSounds, motion["sounds"].string_or("")); sounds >= 0)
        t.sounds = static_cast<audio::SoundSet>(sounds);
    read_bool(root, "dark", &t.dark);

    const json::Value &orion = root["orion"];
    float clouds = file.clouds * 100.0f;
    read_number(orion, "clouds", 0.0f, 200.0f, &clouds);
    file.clouds = clouds / 100.0f;
    read_bool(orion, "motion", &file.motion);
    read_number(orion, "cover_corners", 0.0f, 48.0f, &file.cover_corners);
    if (const int tabs = index_of(kTabStyles, orion["tabs"].string_or("")); tabs >= 0)
        file.chrome.tabs = static_cast<TabStyle>(tabs);
    if (const int ring = index_of(kFocusRings, orion["focus_ring"].string_or("")); ring >= 0)
        file.chrome.focus = static_cast<FocusRing>(ring);
    if (const int plates = index_of(kPlates, orion["plates"].string_or("")); plates >= 0)
        file.chrome.plates = static_cast<Plates>(plates);
    read_bool(orion, "badges", &file.chrome.badges);
    read_bool(orion, "cover_rim", &file.chrome.cover_rim);

    file.bind();
    *out = std::move(file);
    out->bind();
    return true;
}

std::string write_theme(const ThemeFile &file)
{
    const ui::Theme &t = file.theme;
    std::string out = "{\n";
    out += "  \"format\": \"orion-theme\",\n  \"version\": 1,\n";
    out += "  \"id\": " + json::quote(file.id) + ",\n";
    out += "  \"name\": " + json::quote(file.name) + ",\n";
    out += "  \"author\": " + json::quote(file.author) + ",\n";
    out += "  \"family\": " + json::quote(file.family) + ",\n";
    out += "  \"description\": " + json::quote(file.description) + ",\n";

    out += "  \"page\": {\n";
    out += std::string("    \"background\": \"") + background_name(t.backdrop.mode) + "\",\n";
    out += "    \"colors\": [";
    for (int i = 0; i < 4; ++i)
        out += (i ? ", " : "") + colour_text(t.backdrop.colors[i]);
    out += "],\n    \"params\": [";
    for (int i = 0; i < 4; ++i)
        out += (i ? ", " : "") + number_text(t.backdrop.params[i]);
    out += "],\n";
    out += "    \"color\": " + colour_text(t.page) + ",\n";
    out += "    \"text\": " + colour_text(t.page_text) + ",\n";
    out += "    \"text_muted\": " + colour_text(t.page_text_muted) + "\n  },\n";

    out += "  \"palette\": {\n";
    for (std::size_t i = 0; i < std::size(kPalette); ++i)
        out += std::string("    \"") + kPalette[i].key +
               "\": " + colour_text(t.*kPalette[i].member) +
               (i + 1 < std::size(kPalette) ? ",\n" : "\n");
    out += "  },\n";

    const auto flag = [](bool value) { return value ? "true" : "false"; };
    out += "  \"shape\": {\n";
    out += std::string("    \"style\": \"") + kStyles[static_cast<int>(t.style)] + "\",\n";
    out += std::string("    \"corner\": \"") + kCorners[static_cast<int>(t.corner)] + "\",\n";
    out += "    \"radius\": " + number_text(t.radius) + ",\n";
    out += "    \"radius_card\": " + number_text(t.radius_card) + ",\n";
    out += "    \"border\": " + number_text(t.border) + ",\n";
    out += "    \"button_border\": " + number_text(t.button_border) + ",\n";
    out += std::string("    \"pill_chips\": ") + flag(t.pill_chips) + ",\n";
    out += std::string("    \"pill_switches\": ") + flag(t.pill_switches) + ",\n";
    out += "    \"shadow_offset\": " + number_text(t.shadow_offset) + ",\n";
    out += "    \"shadow_blur\": " + number_text(t.shadow_blur) + ",\n";
    out += "    \"focus_width\": " + number_text(t.focus_width) + ",\n";
    out += "    \"focus_gap\": " + number_text(t.focus_gap) + ",\n";
    out += std::string("    \"underline_fields\": ") + flag(t.underline_fields) + "\n  },\n";

    out += "  \"type\": {\n";
    out += std::string("    \"heading\": \"") + kFonts[static_cast<int>(t.heading)] + "\",\n";
    out += std::string("    \"label\": \"") + kFonts[static_cast<int>(t.label)] + "\",\n";
    out += std::string("    \"caps\": ") + flag(t.caps) + ",\n";
    out += "    \"tracking\": " + number_text(t.tracking) + "\n  },\n";

    out += "  \"motion\": {\n";
    out += "    \"omega\": " + number_text(t.omega) + ",\n";
    out += "    \"damping\": " + number_text(t.damping) + ",\n";
    out += std::string("    \"sounds\": \"") + kSounds[std::min(static_cast<int>(t.sounds), 1)] +
           "\"\n  },\n";
    out += std::string("  \"dark\": ") + flag(t.dark) + ",\n";

    out += "  \"orion\": {\n";
    out += "    \"clouds\": " + number_text(std::round(file.clouds * 100.0f)) + ",\n";
    out += std::string("    \"motion\": ") + flag(file.motion) + ",\n";
    out += "    \"cover_corners\": " + number_text(file.cover_corners) + ",\n";
    out +=
        std::string("    \"tabs\": \"") + kTabStyles[static_cast<int>(file.chrome.tabs)] + "\",\n";
    out += std::string("    \"focus_ring\": \"") +
           kFocusRings[static_cast<int>(file.chrome.focus)] + "\",\n";
    out +=
        std::string("    \"plates\": \"") + kPlates[static_cast<int>(file.chrome.plates)] + "\",\n";
    out += std::string("    \"badges\": ") + flag(file.chrome.badges) + ",\n";
    out += std::string("    \"cover_rim\": ") + flag(file.chrome.cover_rim) + "\n  }\n}\n";
    return out;
}

std::string theme_id_from_name(std::string_view name)
{
    std::string id;
    for (char c : name)
    {
        const unsigned char u = static_cast<unsigned char>(c);
        if (std::isalnum(u) != 0 && u < 0x80)
            id += static_cast<char>(std::tolower(u));
        else if (!id.empty() && id.back() != '-')
            id += '-';
        if (id.size() >= 40)
            break;
    }
    while (!id.empty() && id.back() == '-')
        id.pop_back();
    return id;
}

const ThemeFile *ThemeLibrary::find(std::string_view id) const
{
    if (preview_ != nullptr && preview_->id == id)
        return preview_.get();
    for (const auto &file : themes_)
    {
        if (file->id == id)
            return file.get();
    }
    return nullptr;
}

const ThemeFile &ThemeLibrary::fallback() const
{
    if (const ThemeFile *orion = find("orion"))
        return *orion;
    if (!themes_.empty())
        return *themes_.front();
    static const ThemeFile kOrion = from_kit(kit_theme("orion"));
    return kOrion;
}

void ThemeLibrary::add(std::unique_ptr<ThemeFile> file)
{
    file->bind();
    themes_.push_back(std::move(file));
}

namespace
{

// Keys whose value is always text, whatever it looks like ("name = 1999").
bool text_key(std::string_view key)
{
    for (const char *known : {"id", "name", "author", "description", "family", "extends", "format"})
    {
        if (key == known)
            return true;
    }
    return false;
}

bool is_number(std::string_view text)
{
    std::size_t at = text.empty() || text[0] != '-' ? 0 : 1;
    bool digits = false;
    bool dot = false;
    for (; at < text.size(); ++at)
    {
        if (std::isdigit(static_cast<unsigned char>(text[at])) != 0)
            digits = true;
        else if (text[at] == '.' && !dot)
            dot = true;
        else
            return false;
    }
    return digits;
}

// One value as JSON: true and false, a number, else text.
std::string json_value(std::string_view key, std::string_view value)
{
    if (!text_key(key) && (value == "true" || value == "false" || is_number(value)))
        return std::string(value);
    return json::quote(value);
}

std::string trim_text(std::string_view text)
{
    std::size_t start = 0;
    std::size_t end = text.size();
    while (start < end && (text[start] == ' ' || text[start] == '\t'))
        ++start;
    while (end > start && (text[end - 1] == ' ' || text[end - 1] == '\t' || text[end - 1] == '\r'))
        --end;
    return std::string(text.substr(start, end - start));
}

// The line without its comment. A comment starts at "#", ";" or "//" at the
// start of the line, or after a space when a space (or nothing) follows: a
// colour ("#ffc94a") is never one.
std::string without_comment(std::string_view line)
{
    std::string trimmed = trim_text(line);
    if (trimmed.empty() || trimmed[0] == '#' || trimmed[0] == ';' || trimmed.rfind("//", 0) == 0)
        return "";
    bool quoted = false;
    for (std::size_t at = 0; at < trimmed.size(); ++at)
    {
        const char c = trimmed[at];
        if (c == '"')
            quoted = !quoted;
        if (quoted || at == 0 || (trimmed[at - 1] != ' ' && trimmed[at - 1] != '\t'))
            continue;
        const bool spaced = at + 1 >= trimmed.size() || trimmed[at + 1] == ' ' ||
                            trimmed[at + 1] == '\t' || trimmed[at + 1] == '#';
        if ((c == '#' && spaced) || c == ';' ||
            (c == '/' && at + 1 < trimmed.size() && trimmed[at + 1] == '/'))
            return trim_text(std::string_view(trimmed).substr(0, at));
    }
    return trimmed;
}

bool valid_key(std::string_view key)
{
    return !key.empty() &&
           std::all_of(key.begin(), key.end(), [](char c)
                       { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'; });
}

} // namespace

bool theme_text_to_json(std::string_view text, std::string *json, std::string *error)
{
    // Keys in the order written, each section's under its name; a key written
    // twice keeps the later value, as a theme's own value wins over the base.
    struct Section
    {
        std::string name; // empty: the top
        std::vector<std::pair<std::string, std::string>> keys;
    };
    std::vector<Section> sections(1);
    std::size_t current = 0;
    int number = 0;
    std::size_t start = 0;
    while (start <= text.size())
    {
        std::size_t end = text.find('\n', start);
        if (end == std::string_view::npos)
            end = text.size();
        const std::string line = without_comment(text.substr(start, end - start));
        start = end + 1;
        ++number;
        const auto fail = [&](const std::string &why)
        {
            if (error != nullptr)
                *error = "line " + std::to_string(number) + ": " + why;
            return false;
        };
        if (line.empty())
            continue;
        if (line.front() == '[')
        {
            if (line.back() != ']')
                return fail("a section is written [name]");
            const std::string name = trim_text(std::string_view(line).substr(1, line.size() - 2));
            if (!valid_key(name))
                return fail("a section's name is lowercase letters, digits and _");
            current = sections.size();
            for (std::size_t i = 1; i < sections.size(); ++i)
            {
                if (sections[i].name == name)
                    current = i;
            }
            if (current == sections.size())
                sections.push_back({name, {}});
            continue;
        }
        const std::size_t equals = line.find('=');
        if (equals == std::string::npos)
            return fail("expected key = value");
        const std::string key = trim_text(std::string_view(line).substr(0, equals));
        std::string value = trim_text(std::string_view(line).substr(equals + 1));
        if (!valid_key(key))
            return fail("a key is lowercase letters, digits and _");
        std::string as_json;
        if (value.size() >= 2 && value.front() == '"' && value.back() == '"')
            as_json = json::quote(std::string_view(value).substr(1, value.size() - 2));
        else if (key == "colors" || key == "params")
        {
            // A list: colours or numbers, by spaces or commas.
            for (char &c : value)
            {
                if (c == ',')
                    c = ' ';
            }
            as_json = "[";
            std::size_t at = 0;
            while (at < value.size())
            {
                while (at < value.size() && (value[at] == ' ' || value[at] == '\t'))
                    ++at;
                std::size_t stop = at;
                while (stop < value.size() && value[stop] != ' ' && value[stop] != '\t')
                    ++stop;
                if (stop > at)
                    as_json += (as_json.size() > 1 ? ", " : "") +
                               json_value(key, std::string_view(value).substr(at, stop - at));
                at = stop;
            }
            as_json += "]";
        }
        else
            as_json = json_value(key, value);
        auto &keys = sections[current].keys;
        const auto known = std::find_if(keys.begin(), keys.end(),
                                        [&](const auto &entry) { return entry.first == key; });
        if (known != keys.end())
            known->second = as_json;
        else
            keys.emplace_back(key, as_json);
    }
    auto &top = sections.front().keys;
    const auto has = [&](const char *key)
    {
        return std::any_of(top.begin(), top.end(),
                           [&](const auto &entry) { return entry.first == key; });
    };
    // A .theme names itself; its id can come from the name.
    if (!has("id"))
    {
        const auto name = std::find_if(top.begin(), top.end(),
                                       [](const auto &entry) { return entry.first == "name"; });
        json::Value parsed;
        if (name != top.end() && json::parse(name->second, &parsed))
            top.emplace_back("id", json::quote(theme_id_from_name(parsed.string_or(""))));
    }
    std::string out = "{\n";
    bool first = true;
    const auto write = [&](const std::string &key, const std::string &value, const char *indent)
    {
        out += std::string(first ? "" : ",\n") + indent + json::quote(key) + ": " + value;
        first = false;
    };
    for (const auto &[key, value] : top)
        write(key, value, "  ");
    for (std::size_t i = 1; i < sections.size(); ++i)
    {
        std::string inner = "{";
        for (std::size_t k = 0; k < sections[i].keys.size(); ++k)
            inner += std::string(k == 0 ? "" : ", ") + json::quote(sections[i].keys[k].first) +
                     ": " + sections[i].keys[k].second;
        write(sections[i].name, inner + "}", "  ");
    }
    out += "\n}\n";
    *json = std::move(out);
    return true;
}

void ThemeLibrary::read_dir(const std::string &dir, bool user)
{
    if (dir.empty())
        return;
    const ThemeResolver resolve = [this](std::string_view id) { return find(id); };
    for (const save::DirectoryEntry &entry : save::list_directory(dir))
    {
        const std::string &name = entry.name;
        const bool json_file = name.size() > 5 && name.compare(name.size() - 5, 5, ".json") == 0;
        const bool theme_file = name.size() > 6 && name.compare(name.size() - 6, 6, ".theme") == 0;
        if (entry.directory || name.front() == '.' || (!json_file && !theme_file))
            continue;
        const std::string path = dir + "/" + name;
        if (themes_.size() >= kMaxThemes)
        {
            problems_.push_back(path + ": skipped, " + kTooMany);
            continue;
        }
        std::string text;
        std::string why;
        auto file = std::make_unique<ThemeFile>();
        std::string converted;
        if (!save::read_file(path, &text, kMaxThemeFile))
            why = "cannot be read (or is over 256 KiB)";
        else if (theme_file && !theme_text_to_json(text, &converted, &why))
            ; // why says which line
        else if (parse_theme(theme_file ? converted : text, resolve, file.get(), &why) &&
                 find(file->id) != nullptr)
            why = "the id \"" + file->id + "\" is already taken";
        else if (why.empty())
        {
            file->path = path;
            file->user = user;
            add(std::move(file));
            continue;
        }
        problems_.push_back(path + ": " + why);
    }
}

void ThemeLibrary::load(const std::string &builtin_dir, const std::string &user_dir)
{
    themes_.clear();
    problems_.clear();
    user_dir_ = user_dir;
    read_dir(builtin_dir, false);
    if (themes_.empty())
    {
        for (const ui::Theme &theme : ui::themes())
            add(std::make_unique<ThemeFile>(from_kit(theme)));
    }
    // ORION leads, whatever its file is called.
    const auto orion = std::find_if(themes_.begin(), themes_.end(),
                                    [](const auto &file) { return file->id == "orion"; });
    if (orion != themes_.end())
        std::rotate(themes_.begin(), orion, orion + 1);
    read_dir(user_dir, true);
}

ThemeLibrary::Naming ThemeLibrary::naming_for(std::string_view typed,
                                              std::string_view unnamed) const
{
    const std::string name(typed.empty() ? unnamed : typed);
    std::string stem = theme_id_from_name(name);
    if (stem.empty())
        stem = "my-theme"; // a name in letters no file here is named with
    for (int n = 1;; ++n)
    {
        const std::string number = n == 1 ? std::string() : std::to_string(n);
        const std::string id = n == 1 ? stem : stem + "-" + number;
        const ThemeFile *there = find(id);
        const bool again = there != nullptr && !typed.empty() && there->name == name &&
                           there->path == user_dir_ + "/" + id + ".json";
        if (there == nullptr || again)
            return {id, typed.empty() && n > 1 ? name + " " + number : name};
    }
}

bool ThemeLibrary::save_user_theme(ThemeFile file, std::string *error)
{
    const auto fail = [&](std::string why)
    {
        if (error != nullptr)
            *error = std::move(why);
        return false;
    };
    if (!valid_id(file.id))
        return fail("the theme needs a name made of letters or digits");
    const ThemeFile *existing = find(file.id);
    if (existing != nullptr && !existing->user)
        return fail("\"" + file.id + "\" is a built-in theme's id");
    // One more would be skipped the next time ORION opens.
    if (existing == nullptr && themes_.size() >= kMaxThemes)
        return fail(kTooMany);
    if (user_dir_.empty() || !save::ensure_directory(user_dir_))
        return fail("cannot make " + user_dir_);
    const std::string path = user_dir_ + "/" + file.id + ".json";
    const std::string written = save::write_atomic(path, write_theme(file));
    if (!written.empty())
        return fail(written);
    file.path = path;
    file.user = true;
    for (auto &slot : themes_)
    {
        if (slot->id == file.id)
        {
            *slot = std::move(file);
            slot->bind();
            return true;
        }
    }
    add(std::make_unique<ThemeFile>(std::move(file)));
    return true;
}

bool theme_file_name_ok(std::string_view file_name)
{
    constexpr std::string_view kEnding = ".theme";
    if (file_name.size() <= kEnding.size() || file_name.size() > 40 + kEnding.size() ||
        file_name.substr(file_name.size() - kEnding.size()) != kEnding)
        return false;
    const std::string_view stem = file_name.substr(0, file_name.size() - kEnding.size());
    return std::all_of(stem.begin(), stem.end(), [](char c)
                       { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-'; });
}

bool ThemeLibrary::read_shared(std::string_view file_name, std::string_view text, ThemeFile *file,
                               std::string *error) const
{
    const auto fail = [&](std::string why)
    {
        if (error != nullptr)
            *error = std::move(why);
        return false;
    };
    if (!theme_file_name_ok(file_name))
        return fail("its file name is not a theme's");
    if (text.size() > kMaxThemeFile)
        return fail("it is over 256 KiB");
    const std::string stem(file_name.substr(0, file_name.size() - 6));
    std::string converted;
    std::string why;
    // What it extends is a theme that stays: never the one being tried on.
    const ThemeResolver resolve = [this](std::string_view base) -> const ThemeFile *
    {
        for (const auto &known : themes_)
        {
            if (known->id == base)
                return known.get();
        }
        return nullptr;
    };
    if (!theme_text_to_json(text, &converted, &why) || !parse_theme(converted, resolve, file, &why))
        return fail(why);
    // The file's name is the id: one theme a file, and no file can stand in
    // for another theme.
    if (file->id != stem)
        return fail("its id is \"" + file->id + "\", not its file's name");
    for (const auto &known : themes_)
    {
        if (known->id == file->id && !known->user)
            return fail("\"" + file->id + "\" is a built-in theme's id");
    }
    return true;
}

bool ThemeLibrary::kept(std::string_view id) const
{
    return std::any_of(themes_.begin(), themes_.end(),
                       [&](const auto &file) { return file->user && file->id == id; });
}

bool ThemeLibrary::preview_theme(std::string_view file_name, std::string_view text, std::string *id,
                                 std::string *error)
{
    auto file = std::make_unique<ThemeFile>();
    if (!read_shared(file_name, text, file.get(), error))
        return false;
    file->user = true;
    file->bind();
    if (id != nullptr)
        *id = file->id;
    preview_ = std::move(file);
    return true;
}

bool ThemeLibrary::install_user_theme(std::string_view file_name, std::string_view text,
                                      std::string *id, std::string *error)
{
    const auto fail = [&](std::string why)
    {
        if (error != nullptr)
            *error = std::move(why);
        return false;
    };
    // Kept, it is no longer only tried on.
    end_preview();
    ThemeFile file;
    if (!read_shared(file_name, text, &file, error))
        return false;
    const std::string path = user_dir_ + "/" + std::string(file_name);
    const ThemeFile *existing = find(file.id);
    if (existing != nullptr && existing->path != path)
        return fail("a theme of yours is already called “" + file.id + "”");
    if (existing == nullptr && themes_.size() >= kMaxThemes)
        return fail(kTooMany);
    if (user_dir_.empty() || !save::ensure_directory(user_dir_))
        return fail("cannot make " + user_dir_);
    const std::string written = save::write_atomic(path, std::string(text));
    if (!written.empty())
        return fail(written);
    file.path = path;
    file.user = true;
    if (id != nullptr)
        *id = file.id;
    for (auto &slot : themes_)
    {
        if (slot->id == file.id)
        {
            *slot = std::move(file);
            slot->bind();
            return true;
        }
    }
    add(std::make_unique<ThemeFile>(std::move(file)));
    return true;
}

} // namespace hui::orion
