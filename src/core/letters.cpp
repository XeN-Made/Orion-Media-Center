// ORION Media Center - Letters: see letters.hpp.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/letters.hpp"

#include <algorithm>
#include <atomic>
#include <iterator>
#include <utility>

namespace hui
{

namespace
{

// Characters in a row that are typed alike.
struct Run
{
    std::uint32_t first;
    std::uint32_t last;
    std::string_view typed;
};

// In their order: they are searched.
constexpr Run kRuns[] = {
    {0xA0, 0xA0, " "},       // a space that keeps its words together
    {0xA9, 0xA9, ""},        // ©
    {0xAA, 0xAA, "a"},       // ª
    {0xAB, 0xAB, "\""},      // «
    {0xAD, 0xAE, ""},        // a hyphen for the end of a line only, ®
    {0xB2, 0xB2, "2"},       // ²
    {0xB3, 0xB3, "3"},       // ³
    {0xB4, 0xB4, "'"},       // ´
    {0xB9, 0xB9, "1"},       // ¹
    {0xBA, 0xBA, "o"},       // º
    {0xBB, 0xBB, "\""},      // »
    {0xC0, 0xC5, "a"},       // À to Å
    {0xC6, 0xC6, "ae"},      // Æ
    {0xC7, 0xC7, "c"},       // Ç
    {0xC8, 0xCB, "e"},       // È to Ë
    {0xCC, 0xCF, "i"},       // Ì to Ï
    {0xD0, 0xD0, "d"},       // Ð
    {0xD1, 0xD1, "n"},       // Ñ
    {0xD2, 0xD6, "o"},       // Ò to Ö
    {0xD7, 0xD7, "x"},       // ×, which a name says as an x
    {0xD8, 0xD8, "o"},       // Ø
    {0xD9, 0xDC, "u"},       // Ù to Ü
    {0xDD, 0xDD, "y"},       // Ý
    {0xDE, 0xDE, "th"},      // Þ
    {0xDF, 0xDF, "ss"},      // ß
    {0xE0, 0xE5, "a"},       // à to å
    {0xE6, 0xE6, "ae"},      // æ
    {0xE7, 0xE7, "c"},       // ç
    {0xE8, 0xEB, "e"},       // è to ë
    {0xEC, 0xEF, "i"},       // ì to ï
    {0xF0, 0xF0, "d"},       // ð
    {0xF1, 0xF1, "n"},       // ñ
    {0xF2, 0xF6, "o"},       // ò to ö
    {0xF8, 0xF8, "o"},       // ø
    {0xF9, 0xFC, "u"},       // ù to ü
    {0xFD, 0xFD, "y"},       // ý
    {0xFE, 0xFE, "th"},      // þ
    {0xFF, 0xFF, "y"},       // ÿ
    {0x100, 0x105, "a"},     // Ā to ą; from here on capital and small go in pairs
    {0x106, 0x10D, "c"},     // Ć to č
    {0x10E, 0x111, "d"},     // Ď to đ
    {0x112, 0x11B, "e"},     // Ē to ě
    {0x11C, 0x123, "g"},     // Ĝ to ģ
    {0x124, 0x127, "h"},     // Ĥ to ħ
    {0x128, 0x131, "i"},     // Ĩ to ı
    {0x132, 0x133, "ij"},    // Ĳ ĳ
    {0x134, 0x135, "j"},     // Ĵ ĵ
    {0x136, 0x138, "k"},     // Ķ to ĸ
    {0x139, 0x142, "l"},     // Ĺ to ł
    {0x143, 0x14B, "n"},     // Ń to ŋ
    {0x14C, 0x151, "o"},     // Ō to ő
    {0x152, 0x153, "oe"},    // Œ œ
    {0x154, 0x159, "r"},     // Ŕ to ř
    {0x15A, 0x161, "s"},     // Ś to š
    {0x162, 0x167, "t"},     // Ţ to ŧ
    {0x168, 0x173, "u"},     // Ũ to ų
    {0x174, 0x175, "w"},     // Ŵ ŵ
    {0x176, 0x178, "y"},     // Ŷ to Ÿ
    {0x179, 0x17E, "z"},     // Ź to ž
    {0x17F, 0x17F, "s"},     // ſ
    {0x1A0, 0x1A1, "o"},     // Ơ ơ
    {0x1AF, 0x1B0, "u"},     // Ư ư
    {0x218, 0x219, "s"},     // Ș ș
    {0x21A, 0x21B, "t"},     // Ț ț
    {0x2BC, 0x2BC, "'"},     // ʼ
    {0x300, 0x36F, ""},      // an accent on its own, after its letter
    {0x1EA0, 0x1EB7, "a"},   // Ạ to ặ; the last ones are Vietnamese
    {0x1EB8, 0x1EC7, "e"},   // Ẹ to ệ
    {0x1EC8, 0x1ECB, "i"},   // Ỉ to ị
    {0x1ECC, 0x1EE3, "o"},   // Ọ to ợ
    {0x1EE4, 0x1EF1, "u"},   // Ụ to ự
    {0x1EF2, 0x1EF9, "y"},   // Ỳ to ỹ
    {0x2000, 0x200A, " "},   // spaces of every width
    {0x200B, 0x200F, ""},    // no width at all, and which way to read
    {0x2010, 0x2015, "-"},   // hyphens and dashes
    {0x2018, 0x201B, "'"},   // ‘ ’
    {0x201C, 0x201F, "\""},  // “ ”
    {0x2026, 0x2026, "..."}, // …
    {0x202F, 0x202F, " "},   // a narrow space
    {0x2032, 0x2032, "'"},   // ′
    {0x2033, 0x2033, "\""},  // ″
    {0x2039, 0x203A, "'"},   // ‹ ›
    {0x2044, 0x2044, "/"},   // ⁄, which a file name can have
    {0x2060, 0x2060, ""},    // what keeps two words on one line
    {0x2120, 0x2120, ""},    // a service mark
    {0x2122, 0x2122, ""},    // ™
    {0x2212, 0x2212, "-"},   // a minus
    {0x2215, 0x2215, "/"},   // ∕
    {0x2236, 0x2236, ":"},   // ∶
    {0x29F8, 0x29F8, "/"},   // ⧸
    {0x3000, 0x3000, " "},   // a space as wide as a Kanji
    {0xA789, 0xA789, ":"},   // ꞉
    {0xFE00, 0xFE0F, ""},    // which picture is meant by the sign before it
    {0xFEFF, 0xFEFF, ""},    // the mark some files begin with
};

constexpr bool in_order()
{
    for (std::size_t i = 1; i < std::size(kRuns); ++i)
    {
        if (kRuns[i].first <= kRuns[i - 1].last || kRuns[i].last < kRuns[i].first)
            return false;
    }
    return true;
}
static_assert(in_order());

// Ⅰ to Ⅻ, each a character of its own, as Japanese names write them.
constexpr std::string_view kNumerals[] = {"i",   "ii",   "iii", "iv", "v",  "vi",
                                          "vii", "viii", "ix",  "x",  "xi", "xii"};

// Characters that ORION's faces do not have, and in the same order what reads
// the same, where the table above has nothing for one or something less like
// it. Romanian's comma below is a cedilla there, as in many a Romanian text;
// then come the letters that Ukrainian, Belarusian and Serbian have and
// Russian has not.
constexpr std::u32string_view kMissing = U"ȘșȚțЄІЇЈЎєіїјўҐґ★☆〜";
constexpr std::u32string_view kDrawnAs = U"ŞşŢţЕIÏJУеiïjуГг**~";
static_assert(kMissing.size() == kDrawnAs.size());

// An accent that is a character of its own, the letters it goes with, and what
// each is with it, in the same order: all that ORION's faces have.
struct Accent
{
    std::uint32_t mark;
    std::u32string_view plain;
    std::u32string_view whole;
};

constexpr Accent kAccents[] = {
    // grave
    {0x300, U"AEIOUaeiou", U"ÀÈÌÒÙàèìòù"},
    // acute, and the tonos of Greek
    {0x301, U"ACEILNORSUYZaceilnorsuyzΑΕΗΙΟΥΩαεηιουωϊϋ",
     U"ÁĆÉÍĹŃÓŔŚÚÝŹáćéíĺńóŕśúýźΆΈΉΊΌΎΏάέήίόύώΐΰ"},
    // circumflex
    {0x302, U"ACEGHIJOSUWYaceghijosuwy", U"ÂĈÊĜĤÎĴÔŜÛŴŶâĉêĝĥîĵôŝûŵŷ"},
    // tilde
    {0x303, U"AINOUainou", U"ÃĨÑÕŨãĩñõũ"},
    // macron
    {0x304, U"AEIOUaeiou", U"ĀĒĪŌŪāēīōū"},
    // breve
    {0x306, U"AEGIOUaegiouИи", U"ĂĔĞĬŎŬăĕğĭŏŭЙй"},
    // a dot above
    {0x307, U"CEGIZcegz", U"ĊĖĠİŻċėġż"},
    // diaeresis
    {0x308, U"AEIOUYaeiouyΙΥιυЕе", U"ÄËÏÖÜŸäëïöüÿΪΫϊϋЁё"},
    // ring
    {0x30A, U"AUau", U"ÅŮåů"},
    // double acute
    {0x30B, U"OUou", U"ŐŰőű"},
    // caron
    {0x30C, U"CDELNRSTZcdelnrstz", U"ČĎĚĽŇŘŠŤŽčďěľňřšťž"},
    // a comma below
    {0x326, U"STst", U"ȘȚșț"},
    // cedilla
    {0x327, U"CGKLNRSTcgklnrst", U"ÇĢĶĻŅŖŞŢçģķļņŗşţ"},
    // ogonek
    {0x328, U"AEIUaeiu", U"ĄĘĮŲąęįų"},
};

constexpr bool in_pairs()
{
    for (const Accent &accent : kAccents)
    {
        if (accent.plain.size() != accent.whole.size())
            return false;
    }
    return true;
}
static_assert(in_pairs());

const Run *run_of(std::uint32_t c)
{
    const Run *after = std::upper_bound(std::begin(kRuns), std::end(kRuns), c,
                                        [](std::uint32_t character, const Run &run)
                                        { return character < run.first; });
    return after != std::begin(kRuns) && c <= std::prev(after)->last ? std::prev(after) : nullptr;
}

constexpr char small(char c)
{
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
}

constexpr char large(char c)
{
    return c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c;
}

// Whether a letter of the table of runs is a capital: from U+0100 on they and
// the small ones take turns, and in a few places it is the other's turn.
constexpr bool is_capital(std::uint32_t c)
{
    if (c < 0x100)
        return c >= 0xC0 && c <= 0xDE;
    const bool odd =
        (c >= 0x139 && c <= 0x148) || (c >= 0x179 && c <= 0x17E) || c == 0x1AF || c == 0x1B0;
    return (c % 2 == 1) == odd;
}

// A Greek or a Cyrillic capital's small letter, always as far behind it.
std::uint32_t small_letter(std::uint32_t c)
{
    if ((c >= 0x391 && c <= 0x3A9) || (c >= 0x410 && c <= 0x42F))
        return c + 0x20;
    return c >= 0x400 && c <= 0x40F ? c + 0x50 : c;
}

} // namespace

std::uint32_t next_codepoint(std::string_view text, std::size_t *index)
{
    const auto byte = [&](std::size_t at) { return static_cast<unsigned char>(text[at]); };
    const std::size_t i = *index;
    const unsigned char lead = byte(i);
    int length = 1;
    std::uint32_t value = lead;
    if (lead >= 0xf0 && lead < 0xf8)
    {
        length = 4;
        value = lead & 0x07u;
    }
    else if (lead >= 0xe0)
    {
        length = 3;
        value = lead & 0x0fu;
    }
    else if (lead >= 0xc0)
    {
        length = 2;
        value = lead & 0x1fu;
    }
    else if (lead >= 0x80)
    {
        *index = i + 1;
        return 0xfffd;
    }
    if (i + static_cast<std::size_t>(length) > text.size())
    {
        *index = text.size();
        return 0xfffd;
    }
    for (int k = 1; k < length; ++k)
    {
        const unsigned char continuation = byte(i + static_cast<std::size_t>(k));
        if ((continuation & 0xc0u) != 0x80u)
        {
            *index = i + 1;
            return 0xfffd;
        }
        value = (value << 6) | (continuation & 0x3fu);
    }
    *index = i + static_cast<std::size_t>(length);
    return value;
}

bool is_letter(std::uint32_t c)
{
    if (c < 0x80)
        return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
    if (c < 0xC0)
        return c == 0xAA || c == 0xB5 || c == 0xBA;
    const bool sign = c == 0xD7 || c == 0xF7;
    // Those of ASCII as wide as a Kanji: around the digits, the capitals and
    // the small letters there.
    const bool wide = (c >= 0xFF01 && c <= 0xFF0F) || (c >= 0xFF1A && c <= 0xFF20) ||
                      (c >= 0xFF3B && c <= 0xFF40) || (c >= 0xFF5B && c <= 0xFF65);
    const bool symbols = (c >= 0x2000 && c <= 0x2BFF) || (c >= 0x3000 && c <= 0x3004) ||
                         (c >= 0x3008 && c <= 0x3020) || c == 0x30FB || c == 0xA789 ||
                         (c >= 0xFE00 && c <= 0xFE6F) || (c >= 0xFFF0 && c <= 0xFFFF) ||
                         c >= 0x1F000;
    return !sign && !wide && !symbols;
}

void append_codepoint(std::string *text, std::uint32_t c)
{
    const auto add = [text](std::uint32_t byte) { *text += static_cast<char>(byte); };
    if (c < 0x80)
        return add(c);
    if (c < 0x800)
        add(0xC0 | (c >> 6));
    else if (c < 0x10000)
    {
        add(0xE0 | (c >> 12));
        add(0x80 | ((c >> 6) & 0x3F));
    }
    else
    {
        add(0xF0 | ((c >> 18) & 0x07));
        add(0x80 | ((c >> 12) & 0x3F));
        add(0x80 | ((c >> 6) & 0x3F));
    }
    add(0x80 | (c & 0x3F));
}

std::string plain_name(std::string_view name)
{
    std::string plain;
    plain.reserve(name.size());
    for (std::size_t at = 0; at < name.size();)
    {
        if (static_cast<unsigned char>(name[at]) < 0x80)
        {
            plain += small(name[at++]);
            continue;
        }
        const std::size_t start = at;
        std::uint32_t c = next_codepoint(name, &at);
        std::size_t after = at;
        // An accent after its letter goes with it: й and ё are no и and е.
        // The Latin letters lose theirs in any case.
        const std::uint32_t whole =
            at < name.size() ? with_accent(c, next_codepoint(name, &after)) : 0;
        if (whole != 0)
        {
            c = whole;
            at = after;
        }
        if (const Run *run = run_of(c))
            plain += run->typed;
        else if (c >= 0xFF01 && c <= 0xFF5E) // those of ASCII, as wide as a Kanji
            plain += small(static_cast<char>(c - 0xFF01 + '!'));
        else if (c >= 0x2160 && c <= 0x217F && (c & 0x0F) < std::size(kNumerals))
            plain += kNumerals[c & 0x0F];
        else if (const std::uint32_t letter = small_letter(c); letter != c || whole != 0)
            append_codepoint(&plain, letter);
        else
            plain += name.substr(start, at - start);
    }
    return plain;
}

std::uint32_t with_accent(std::uint32_t letter, std::uint32_t accent)
{
    for (const Accent &one : kAccents)
    {
        if (one.mark != accent)
            continue;
        const std::size_t at = one.plain.find(static_cast<char32_t>(letter));
        return at != std::u32string_view::npos ? static_cast<std::uint32_t>(one.whole[at]) : 0;
    }
    return 0;
}

std::optional<std::string> look_alike(std::uint32_t c)
{
    // A line's end or a tab parts two words; the rest of these are no text.
    if (c < 0x20 || (c >= 0x7F && c < 0xA0))
        return c >= 0x09 && c <= 0x0D ? " " : "";
    std::string drawn;
    if (const std::size_t at = kMissing.find(static_cast<char32_t>(c));
        at != std::u32string_view::npos)
    {
        append_codepoint(&drawn, static_cast<std::uint32_t>(kDrawnAs[at]));
        return drawn;
    }
    if (c >= 0xFF01 && c <= 0xFF5E) // those of ASCII, as wide as a Kanji
        return std::string(1, static_cast<char>(c - 0xFF01 + '!'));
    bool capital = false;
    if (const Run *run = run_of(c))
    {
        drawn = run->typed;
        capital = is_capital(c);
    }
    else if (c >= 0x2160 && c <= 0x217F && (c & 0x0F) < std::size(kNumerals))
    {
        drawn = kNumerals[c & 0x0F];
        capital = c < 0x2170;
    }
    else
        return std::nullopt;
    if (capital)
        std::transform(drawn.begin(), drawn.end(), drawn.begin(), large);
    return drawn;
}

namespace
{

// Asked by the scans, which have threads of their own.
std::atomic<bool> east_asian_read{false};
std::atomic<bool> japanese_there{true};
std::atomic<bool> chinese_there{true};

// Kana and the Chinese characters, with the marks that repeat one.
bool is_east_asian(std::uint32_t c)
{
    return (c >= 0x3005 && c <= 0x3007) || (c >= 0x3041 && c <= 0x30FF) ||
           (c >= 0x3105 && c <= 0x312F) || (c >= 0x4E00 && c <= 0x9FFF) ||
           (c >= 0xFF66 && c <= 0xFF9F);
}

} // namespace

void read_east_asian(bool read)
{
    east_asian_read.store(read);
}

void draw_east_asian(bool japanese, bool chinese)
{
    japanese_there.store(japanese);
    chinese_there.store(chinese);
}

bool language_drawn(std::string_view code)
{
    if (code.starts_with("ja"))
        return japanese_there.load();
    return !code.starts_with("zh") || chinese_there.load();
}

bool can_be_read(std::string_view name)
{
    const bool east_asian = east_asian_read.load();
    for (std::size_t at = 0; at < name.size();)
    {
        const std::uint32_t c = next_codepoint(name, &at);
        const bool had = c < 0x180 || (c >= 0x386 && c <= 0x3CE) || c == 0x401 ||
                         (c >= 0x410 && c <= 0x44F) || c == 0x451 ||
                         (east_asian && is_east_asian(c));
        // U+FFFD: the text is no UTF-8 there.
        if (c == 0xFFFD || (is_letter(c) && !had && !look_alike(c)))
            return false;
    }
    return true;
}

std::string name_to_show(const std::vector<std::string> &names)
{
    const auto named = [](const std::string &name) { return !name.empty(); };
    const auto read = std::find_if(names.begin(), names.end(), [&](const std::string &name)
                                   { return named(name) && can_be_read(name); });
    if (read != names.end())
        return *read;
    const auto any = std::find_if(names.begin(), names.end(), named);
    return any != names.end() ? *any : std::string();
}

bool name_before(std::string_view a, std::string_view b)
{
    const std::string first = plain_name(a);
    const std::string second = plain_name(b);
    return first != second ? first < second : a < b;
}

void sort_names(std::vector<std::string> *names)
{
    // Each name is made plain once: a whole library can be ticked, and
    // comparing it name by name would do so a dozen times over.
    std::vector<std::pair<std::string, std::string>> keyed;
    keyed.reserve(names->size());
    for (std::string &name : *names)
    {
        std::string plain = plain_name(name);
        keyed.emplace_back(std::move(plain), std::move(name));
    }
    std::sort(keyed.begin(), keyed.end());
    for (std::size_t i = 0; i < keyed.size(); ++i)
        (*names)[i] = std::move(keyed[i].second);
}

} // namespace hui
