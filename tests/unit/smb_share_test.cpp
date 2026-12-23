// ORION Media Center - Tests: the SMB share server's hashes, sign-in check, paths and wildcards.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "../../payload/smbshare/smb_crypto.h"
#include "../../payload/smbshare/smb_server.h"

#include <gtest/gtest.h>

#include <cctype>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace
{

std::string hex(const std::uint8_t *data, std::size_t size)
{
    std::string text;
    char pair[3];
    for (std::size_t i = 0; i < size; ++i)
    {
        std::snprintf(pair, sizeof(pair), "%02x", data[i]);
        text += pair;
    }
    return text;
}

std::vector<std::uint8_t> utf16(const std::string &text)
{
    std::vector<std::uint8_t> out;
    for (const char c : text)
    {
        out.push_back(static_cast<std::uint8_t>(c));
        out.push_back(0);
    }
    return out;
}

// The published vectors: RFC 1320 (MD4), RFC 1321 (MD5), FIPS 180-2
// (SHA-256), RFC 2104 and 4231 (their HMACs).
TEST(SmbShareCrypto, MatchesThePublishedVectors)
{
    std::uint8_t out[32];
    smb_md4("abc", 3, out);
    EXPECT_EQ(hex(out, 16), "a448017aaf21d8525fc10ae87aa6729d");
    smb_md5("abc", 3, out);
    EXPECT_EQ(hex(out, 16), "900150983cd24fb0d6963f7d28e17f72");
    // 80 bytes: past one block.
    std::string digits;
    for (int i = 0; i < 8; ++i)
        digits += "1234567890";
    smb_md5(digits.data(), digits.size(), out);
    EXPECT_EQ(hex(out, 16), "57edf4a22be3c955ac49da2e2107b67a");
    smb_md4(digits.data(), digits.size(), out);
    EXPECT_EQ(hex(out, 16), "e33b4ddc9c38f2199c3e7b164fcc0536");

    smb_sha256_t sha;
    smb_sha256_init(&sha);
    smb_sha256_update(&sha, "abc", 3);
    smb_sha256_final(&sha, out);
    EXPECT_EQ(hex(out, 32), "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");

    const std::vector<std::uint8_t> key16(16, 0x0b);
    smb_hmac_md5(key16.data(), key16.size(), "Hi There", 8, out);
    EXPECT_EQ(hex(out, 16), "9294727a3638bb1c13f48ef8158bfc9d");

    const std::vector<std::uint8_t> key20(20, 0x0b);
    smb_hmac_sha256_t mac;
    smb_hmac_sha256_init(&mac, key20.data(), key20.size());
    smb_hmac_sha256_update(&mac, "Hi ", 3); // in two pieces, as signing feeds it
    smb_hmac_sha256_update(&mac, "There", 5);
    smb_hmac_sha256_final(&mac, out);
    EXPECT_EQ(hex(out, 32), "b0344c61d8db38535ca8afceaf0bf12b881dc200c9833da726e9376c2e32cff7");

    std::uint8_t text[] = {'P', 'l', 'a', 'i', 'n', 't', 'e', 'x', 't'};
    const std::uint8_t rc4_key[] = {'K', 'e', 'y'};
    smb_rc4(rc4_key, sizeof(rc4_key), text, sizeof(text));
    EXPECT_EQ(hex(text, sizeof(text)), "bbf316e8d940af0ad3");
}

// Nothing at all is a message too, and may come without a pointer: an empty
// vector has none. (The same RFCs give these.)
TEST(SmbShareCrypto, HashesNothingAtAll)
{
    const std::vector<std::uint8_t> nothing;
    ASSERT_EQ(nothing.data(), nullptr);
    std::uint8_t out[32];
    smb_md4(nothing.data(), 0, out);
    EXPECT_EQ(hex(out, 16), "31d6cfe0d16ae931b73c59d7e0c089c0");
    smb_md5(nothing.data(), 0, out);
    EXPECT_EQ(hex(out, 16), "d41d8cd98f00b204e9800998ecf8427e");
    smb_sha256_t sha;
    smb_sha256_init(&sha);
    smb_sha256_update(&sha, nothing.data(), 0);
    smb_sha256_final(&sha, out);
    EXPECT_EQ(hex(out, 32), "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");

    const std::vector<std::uint8_t> key16(16, 0x0b);
    smb_hmac_md5(key16.data(), key16.size(), nothing.data(), 0, out);
    EXPECT_EQ(hex(out, 16), "c9e99a43cd8fa24a840aa85c7cca0061");
    smb_hmac_md5(nothing.data(), 0, nothing.data(), 0, out);
    EXPECT_EQ(hex(out, 16), "74e6f7298a9c2d168935f58c001bad88");
    smb_hmac_sha256_t mac;
    smb_hmac_sha256_init(&mac, nothing.data(), 0);
    smb_hmac_sha256_update(&mac, nothing.data(), 0);
    smb_hmac_sha256_final(&mac, out);
    EXPECT_EQ(hex(out, 32), "b613679a0814d9ec772f95d778c35fc5ff1697c493715653c6c712144292c5ad");

    // RC4 has no empty key: the text stays as it was.
    std::uint8_t text[] = {'P', 'l', 'a', 'i', 'n'};
    smb_rc4(nothing.data(), 0, text, sizeof(text));
    EXPECT_EQ(hex(text, sizeof(text)), "506c61696e");
}

// [MS-NLMP] 4.2.2.1.2 and 4.2.4: user "User", domain "Domain", password
// "Password", the server's challenge 0123456789abcdef.
TEST(SmbShareCrypto, ChecksMicrosoftsNtlmv2Example)
{
    std::uint8_t hash[16];
    smb_nt_hash("Password", hash);
    EXPECT_EQ(hex(hash, 16), "a4f49c406510bdcab6824ee7c30fd852");

    const std::uint8_t challenge[8] = {0x01, 0x23, 0x45, 0x67, 0x89, 0xab, 0xcd, 0xef};
    std::vector<std::uint8_t> temp = {1, 1, 0, 0, 0, 0, 0, 0}; // versions, then zeros
    temp.insert(temp.end(), 8, 0);                             // the time
    temp.insert(temp.end(), 8, 0xaa);                          // the client's challenge
    temp.insert(temp.end(), 4, 0);
    const auto pair = [&](std::uint16_t id, const std::string &value)
    {
        const std::vector<std::uint8_t> wide = utf16(value);
        temp.push_back(static_cast<std::uint8_t>(id));
        temp.push_back(0);
        temp.push_back(static_cast<std::uint8_t>(wide.size()));
        temp.push_back(0);
        temp.insert(temp.end(), wide.begin(), wide.end());
    };
    pair(2, "Domain");
    pair(1, "Server");
    temp.insert(temp.end(), 4, 0); // the end of the pairs
    temp.insert(temp.end(), 4, 0);
    // The response is NTProofStr, then temp.
    const std::string proof = "68cd0ab851e51c96aabc927bebef6a1c";
    std::vector<std::uint8_t> response;
    for (std::size_t i = 0; i < proof.size(); i += 2)
        response.push_back(static_cast<std::uint8_t>(std::stoul(proof.substr(i, 2), nullptr, 16)));
    response.insert(response.end(), temp.begin(), temp.end());

    std::uint8_t key[16];
    ASSERT_EQ(
        smb_ntlmv2_check(hash, "User", "Domain", challenge, response.data(), response.size(), key),
        1);
    EXPECT_EQ(hex(key, 16), "8de40ccadbc14a82f15cb0ad0de95ca3");
    // The user's case does not matter; the domain and the password do.
    EXPECT_EQ(
        smb_ntlmv2_check(hash, "user", "Domain", challenge, response.data(), response.size(), key),
        1);
    EXPECT_EQ(
        smb_ntlmv2_check(hash, "User", "Other", challenge, response.data(), response.size(), key),
        0);
    std::uint8_t wrong[16];
    smb_nt_hash("password", wrong);
    EXPECT_EQ(
        smb_ntlmv2_check(wrong, "User", "Domain", challenge, response.data(), response.size(), key),
        0);
    // A proof wrong in any one place is wrong, the last as much as the first.
    for (const std::size_t at : {std::size_t{0}, std::size_t{7}, std::size_t{15}})
    {
        std::vector<std::uint8_t> off = response;
        off[at] ^= 0x01;
        EXPECT_EQ(smb_ntlmv2_check(hash, "User", "Domain", challenge, off.data(), off.size(), key),
                  0)
            << "byte " << at;
    }
}

std::string share_path(const char *root, const std::string &name)
{
    const std::vector<std::uint8_t> wide = utf16(name);
    char out[512];
    const std::size_t n = smb_share_path(root, wide.data(), wide.size(), out, sizeof(out));
    return n == 0 ? std::string("(refused)") : std::string(out, n);
}

// What a client names stays under the share; ".." and streams are refused.
TEST(SmbShare, KeepsPathsInsideTheShare)
{
    EXPECT_EQ(share_path("/mnt/usb0", ""), "/mnt/usb0");
    EXPECT_EQ(share_path("/mnt/usb0/", ""), "/mnt/usb0");
    EXPECT_EQ(share_path("/mnt/usb0", "homebrew\\PPSA01234-app\\eboot.bin"),
              "/mnt/usb0/homebrew/PPSA01234-app/eboot.bin");
    EXPECT_EQ(share_path("/mnt/usb0", "\\games\\.\\a"), "/mnt/usb0/games/a");
    EXPECT_EQ(share_path("/mnt/usb0", "games\\..\\..\\etc"), "(refused)");
    EXPECT_EQ(share_path("/mnt/usb0", ".."), "(refused)");
    EXPECT_EQ(share_path("/mnt/usb0", "file.txt:Zone.Identifier"), "(refused)");
}

TEST(SmbShare, MatchesWindowsWildcards)
{
    EXPECT_TRUE(smb_wildcard_match("*", "anything.pkg"));
    EXPECT_TRUE(smb_wildcard_match("*", ""));
    EXPECT_TRUE(smb_wildcard_match("*.PKG", "game.pkg"));
    EXPECT_FALSE(smb_wildcard_match("*.pkg", "game.pkg.part"));
    EXPECT_TRUE(smb_wildcard_match("eboot.bin", "EBOOT.BIN"));
    EXPECT_TRUE(smb_wildcard_match("g?me*", "game.rar"));
    EXPECT_TRUE(smb_wildcard_match("<.<", "x.y")); // DOS forms
    EXPECT_FALSE(smb_wildcard_match("a", "ab"));
    EXPECT_TRUE(smb_wildcard_match("", ""));
    EXPECT_FALSE(smb_wildcard_match("", "a"));
    EXPECT_FALSE(smb_wildcard_match("?", "")); // a letter, not none
    EXPECT_TRUE(smb_wildcard_match(">\"t>t", "a.txt"));
    EXPECT_TRUE(smb_wildcard_match("**a**", "a"));
    EXPECT_TRUE(smb_wildcard_match("*ab*ab", "abab"));
    EXPECT_TRUE(smb_wildcard_match("*aab", "aaab")); // the star gives back what it took
    EXPECT_FALSE(smb_wildcard_match("*ab*ab", "aba"));
    EXPECT_TRUE(smb_wildcard_match("a*", "a"));
    EXPECT_FALSE(smb_wildcard_match("a*b", "a"));
}

// The same question answered the plain way, with a table of which end of
// the pattern matches which end of the name.
bool matches_plainly(const std::string &pattern, const std::string &name)
{
    const auto lower = [](char c) { return std::tolower(static_cast<unsigned char>(c)); };
    std::vector<std::vector<char>> ok(pattern.size() + 1, std::vector<char>(name.size() + 1, 0));
    ok[pattern.size()][name.size()] = 1;
    for (std::size_t p = pattern.size(); p-- > 0;)
    {
        char c = pattern[p];
        c = c == '<' ? '*' : c == '>' ? '?' : c == '"' ? '.' : c;
        for (std::size_t n = name.size() + 1; n-- > 0;)
        {
            if (c == '*')
                ok[p][n] = ok[p + 1][n] != 0 || (n < name.size() && ok[p][n + 1] != 0);
            else if (n < name.size() && (c == '?' || lower(c) == lower(name[n])))
                ok[p][n] = ok[p + 1][n + 1];
        }
    }
    return ok[0][0] != 0;
}

// Every short pattern over every short name, by the thousand: the quick
// matcher says what the plain one does.
TEST(SmbShare, WildcardsAgreeWithThePlainWay)
{
    const std::string pattern_letters = "aAb.*?<>\"*";
    const std::string name_letters = "aBb.";
    std::uint32_t state = 20261222u;
    const auto next = [&state](std::size_t below)
    {
        state = state * 1664525u + 1013904223u;
        return static_cast<std::size_t>((state >> 8) % below);
    };
    for (int round = 0; round < 40000; ++round)
    {
        std::string pattern(next(9), ' ');
        for (char &c : pattern)
            c = pattern_letters[next(pattern_letters.size())];
        std::string name(next(9), ' ');
        for (char &c : name)
            c = name_letters[next(name_letters.size())];
        ASSERT_EQ(smb_wildcard_match(pattern.c_str(), name.c_str()) != 0,
                  matches_plainly(pattern, name))
            << "\"" << pattern << "\" over \"" << name << "\"";
    }
}

// A pattern is the client's to choose. One of many stars over a long name
// that all but matches took the old matcher longer than anyone would wait
// (eight stars over sixty letters: twelve seconds); now it is a few thousand
// steps, so ten thousand such questions are answered at once.
TEST(SmbShare, ManyStarsCostNoMoreThanFew)
{
    std::string pattern;
    for (int i = 0; i < 100; ++i)
        pattern += "*a";
    pattern += "*b";
    const std::string name(250, 'a');
    for (int i = 0; i < 10000; ++i)
        ASSERT_FALSE(smb_wildcard_match(pattern.c_str(), name.c_str()));
    EXPECT_TRUE(smb_wildcard_match(pattern.c_str(), (name + "b").c_str()));
}

} // namespace
