// ORION Media Center - Tests: why something failed, in the language in use.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/reasons.hpp"

#include "core/i18n.hpp"
#include "orion/fetch_text.hpp"
#include "orion/languages.hpp"
#include "orion/romm.hpp"
#include "orion/shares.hpp"

#include <gtest/gtest.h>

#include <string>
#include <string_view>
#include <vector>

namespace
{

using hui::orion::reason;

class OrionReasons : public ::testing::Test
{
  protected:
    void SetUp() override
    {
        languages_.load(HUI_SOURCE_DIR "/assets/lang", "");
    }
    void TearDown() override
    {
        hui::i18n::use(nullptr);
    }

    void speak(std::string_view code)
    {
        const hui::i18n::Language *language = languages_.pick(std::string(code), "");
        ASSERT_NE(language, nullptr) << code;
        hui::i18n::use(language);
    }

    hui::orion::LanguageLibrary languages_;
};

// In English a reason is what it was, whoever gave it (but for a network
// drive's server: see OfADrivesServerAreInPlainWords).
TEST_F(OrionReasons, StayAsTheyAreInEnglish)
{
    for (const char *one :
         {"", "too large", "HTTP 500", "cannot write /data/a.zip (errno 28)", "Game Boy: too large",
          "could not write eboot.bin: open: No space left on device", "{0}", ": ",
          "a: ", "Got SMB2_STATUS_DFS_UNAVAILABLE"})
        EXPECT_EQ(reason(one), one);
}

// ORION's own are put into the language, with the path, the name or the
// number that is in them; one reason for another part by part.
TEST_F(OrionReasons, AreSaidInTheLanguageInUse)
{
    speak("de");
    EXPECT_EQ(reason("too large"), "zu groß");
    EXPECT_EQ(reason("could not write the file (disk full?)"),
              "die Datei konnte nicht geschrieben werden (Laufwerk voll?)");
    EXPECT_EQ(reason("could not write /data/homebrew/a.ffpkg (disk full?)"),
              "/data/homebrew/a.ffpkg konnte nicht geschrieben werden (Laufwerk voll?)");
    EXPECT_EQ(reason("cannot write /data/a.zip (errno 28)"),
              "/data/a.zip lässt sich nicht schreiben (errno 28)");
    EXPECT_EQ(reason("cannot make the folder of /mnt/usb0/a"),
              "der Ordner von /mnt/usb0/a lässt sich nicht anlegen");
    EXPECT_EQ(reason("cannot make /mnt/usb0/a"), "/mnt/usb0/a lässt sich nicht anlegen");
    EXPECT_EQ(reason("could not find NAS on the network: use its IP address instead, like "
                     "192.168.1.20 (on Windows: Settings, Network, your connection, IPv4 address)"),
              "NAS wurde im Netzwerk nicht gefunden: Nimm stattdessen die IP-Adresse, etwa "
              "192.168.1.20 (unter Windows: Einstellungen, Netzwerk, deine Verbindung, "
              "IPv4-Adresse)");
    EXPECT_EQ(reason("the download failed: Timeout was reached"),
              "der Download ist fehlgeschlagen: Zeit überschritten");
    EXPECT_EQ(reason("could not write eboot.bin: open: No space left on device"),
              "eboot.bin konnte nicht geschrieben werden: open: kein Platz mehr auf dem Laufwerk");
    EXPECT_EQ(reason("the archive is damaged: a volume is missing"),
              "das Archiv ist beschädigt: ein Teil fehlt");
    EXPECT_EQ(reason("Game Boy: too large"), "Game Boy: zu groß");
}

// What ORION has no words for stays as it came: a server's answer, a
// library's, and what only looks like one of its own.
TEST_F(OrionReasons, OfOthersStayAsTheyCame)
{
    speak("de");
    for (const char *one :
         {"HTTP 500", "Got SMB2_STATUS_DFS_UNAVAILABLE", "too large a file", "cannot find ",
          "cannot write /data/a.zip", "cannot write  (errno 28)", "cannot write a (errno 28) b",
          "Can't rename", "the title is not known", ""})
        EXPECT_EQ(reason(one), one);
}

// What the PC of a network drive answers was told in its own words: a number
// and a name in capitals. In plain ones now, in every language, with the
// folder it is about; what they say nothing about stays as it came.
TEST_F(OrionReasons, OfADrivesServerAreInPlainWords)
{
    const std::string denied =
        "Paper Boats/data/shut: Query directory failed with (0xc0000022) STATUS_ACCESS_DENIED.";
    const std::string held = "a.ffpkg: Open failed with (0xc0000043) STATUS_SHARING_VIOLATION.";
    const std::string gone =
        "Paper Boats: Open failed with (0xc0000034) STATUS_OBJECT_NAME_NOT_FOUND.";
    EXPECT_EQ(reason(denied), "Paper Boats/data/shut: Permission denied");
    EXPECT_EQ(reason(held), "a.ffpkg: another program has it open");
    EXPECT_EQ(reason(gone), "Paper Boats: No such file or directory");
    EXPECT_EQ(reason("Open failed with (0xc000003a) STATUS_OBJECT_PATH_NOT_FOUND."),
              "No such file or directory");
    speak("de");
    EXPECT_EQ(reason(denied), "Paper Boats/data/shut: kein Zugriff");
    EXPECT_EQ(reason(held), "a.ffpkg: ein anderes Programm hat es geöffnet");
    EXPECT_EQ(reason(gone), "Paper Boats: Datei oder Ordner fehlt");
    const std::string other = "Open failed with (0xc00000bb) STATUS_NOT_SUPPORTED.";
    EXPECT_EQ(reason(other), other);
    for (const char *code : {"es", "hu", "pt-BR", "sv", "ja", "zh-Hans"})
    {
        speak(code);
        EXPECT_TRUE(reason(held).starts_with("a.ffpkg: ")) << code;
        EXPECT_EQ(reason(held).find("another program"), std::string::npos) << code;
    }
}

// A PC that goes to sleep in the middle of a copy: what the SMB library says
// of its sockets, in one of its many ways, is that the connection broke off.
TEST_F(OrionReasons, OfADriveThatWentAwayAreInPlainWords)
{
    const std::string file = "Moon Garden/data/level.bin: ";
    for (const char *said :
         {"Read from socket failed, errno:54. Closing socket.",
          "Read from socket failed, remote closed connection.",
          "smb2_service failed with : smb2_service: POLLHUP, socket error.",
          "smb2_service (in) failed with : Read from socket failed, errno:60. Closing socket.",
          "smb2_service: socket error Connection reset by peer(54).",
          "Error when writing to socket :32 Broken pipe", "Poll failed",
          "Read/Write failed with (0xc000020c) SMB2_STATUS_CONNECTION_DISCONNECTED",
          "Read/Write failed with (0xc00000c9) SMB2_STATUS_NETWORK_NAME_DELETED",
          "Read/Write failed with (0xc0000203) SMB2_STATUS_USER_SESSION_DELETED"})
        EXPECT_EQ(reason(file + said), file + "the connection broke off") << said;
    const std::string silent = "Read/Write failed with (0xc00000b5) SMB2_STATUS_IO_TIMEOUT";
    EXPECT_EQ(reason(file + silent), file + "the server did not answer");
    speak("de");
    EXPECT_EQ(reason(file + "Poll failed"), file + "die Verbindung ist abgebrochen");
    EXPECT_EQ(reason(file + silent), file + "der Server hat nicht geantwortet");
}

// One that was never there: a PC that is off, said to have broken off a
// connection it never had, and one that shares nothing, of which the player
// read "Socket connect failed with 61".
TEST_F(OrionReasons, OfADriveThatCannotBeReachedAreInPlainWords)
{
    const std::string off = "Timeout expired and no connection exists\n";
    const std::string nothing_shared = "Socket connect failed with 61";
    EXPECT_EQ(reason(off), "the server did not answer");
    EXPECT_EQ(reason(nothing_shared), "Could not connect to server");
    EXPECT_EQ(reason("Connect failed with errno : No route to host(65)"),
              "Could not connect to server");
    speak("de");
    EXPECT_EQ(reason(off), "der Server hat nicht geantwortet");
    EXPECT_EQ(reason(nothing_shared), "keine Verbindung zum Server");
}

// A sign-in that was refused says what to do about it, once.
TEST_F(OrionReasons, OfARefusedSignInSayWhatToDo)
{
    using hui::orion::share_hint;
    using hui::orion::share_reason_in;
    for (const char *said : {"Session setup failed with (0xc000006d) STATUS_LOGON_FAILURE",
                             "Session setup failed with (0xc000006e) STATUS_ACCOUNT_RESTRICTION",
                             "Session setup failed with (0xc0000072) STATUS_ACCOUNT_DISABLED",
                             "Tree Connect failed with (0xc00000cc) STATUS_BAD_NETWORK_NAME. "})
    {
        ASSERT_STRNE(share_hint(said), "") << said;
        EXPECT_EQ(reason(said), share_hint(said));
        EXPECT_EQ(share_reason_in(nullptr, said), share_hint(said));
    }
    // A folder that may not be opened: why, and then what to do.
    const std::string denied = "Open failed with (0xc0000022) STATUS_ACCESS_DENIED.";
    EXPECT_EQ(share_reason_in(nullptr, denied),
              std::string("Permission denied. ") + share_hint(denied));
    EXPECT_EQ(share_reason_in(nullptr, "no answer"), "no answer");
    speak("de");
    EXPECT_EQ(share_reason_in(hui::i18n::current(), "STATUS_LOGON_FAILURE"),
              "Benutzername oder Passwort ist falsch. Ein Microsoft-Konto meldet sich mit seiner "
              "E-Mail-Adresse und seinem Passwort an, nicht mit der PIN");
    EXPECT_TRUE(share_reason_in(hui::i18n::current(), denied).starts_with("kein Zugriff. Dieser"))
        << share_reason_in(hui::i18n::current(), denied);
}

// The sentences they come in: a job's end, RomM's sync.
TEST_F(OrionReasons, ComeWithTheirSentenceInOneLanguage)
{
    using hui::orion::Fetch;
    speak("de");
    for (const Fetch what :
         {Fetch::drive_game, Fetch::romm_save, Fetch::romm_state, Fetch::romm_game})
        EXPECT_NE(hui::orion::fetched_text(what, "Moon Garden", "too large").find(": zu groß"),
                  std::string::npos)
            << hui::orion::fetched_text(what, "Moon Garden", "too large");
    hui::orion::RommSync::Progress sync;
    sync.error = "the server's answer is not a list of systems";
    const std::string said = "die Antwort des Servers ist keine Liste von Systemen";
    EXPECT_NE(hui::orion::romm_result_text(sync).find(said), std::string::npos);
    EXPECT_NE(hui::orion::romm_failure_note(sync).find(said), std::string::npos);
    sync.listed = true;
    EXPECT_NE(hui::orion::romm_result_text(sync).find(said), std::string::npos);
    sync.error.clear();
    sync.saves_error = "not a list";
    EXPECT_NE(hui::orion::romm_result_text(sync).find(": keine Liste"), std::string::npos);
    EXPECT_NE(hui::orion::romm_failure_note(sync).find(": keine Liste"), std::string::npos);
}

// Every language has words for all of them, and keeps what fills them.
TEST_F(OrionReasons, HaveWordsInEveryLanguage)
{
    const std::vector<std::string> given = {
        "no network",
        "cannot find nas",
        "cannot write /data/a (errno 5)",
        "could not write /data/a (disk full?)",
        "cannot rename the download (errno 5)",
        "could not replace eboot.bin (errno 13)",
        "SHA256SUMS does not list PPSA99062.zip",
        "made for a newer ORION (version 2)",
        "Input/output error",
        "stopped",
        "ShadowMountPlus did not answer (is it running?)",
        "Could not connect to server",
        "ends early",
        "a theme of yours is already called “deep-tide”",
        "ORION keeps at most 128 themes",
        "cannot make /data/orion/themes",
        "the download failed: Timeout was reached",
    };
    for (const char *code : {"de", "es", "hu", "pt-BR", "sv", "ja", "zh-Hans"})
    {
        speak(code);
        for (const std::string &one : given)
        {
            const std::string said = reason(one);
            EXPECT_NE(said, one) << code;
            // As another thread says it, which is given the language.
            EXPECT_EQ(hui::orion::reason_in(hui::i18n::current(), one), said) << code;
            EXPECT_EQ(hui::orion::reason_in(nullptr, one), one);
            EXPECT_EQ(said.find('{'), std::string::npos) << code << ": " << said;
            for (const char *kept : {"/data/a", "eboot.bin", "PPSA99062.zip", "nas ", "errno 5",
                                     "errno 13", "ShadowMountPlus"})
            {
                if (one.find(kept) != std::string::npos)
                    EXPECT_NE(said.find(kept), std::string::npos) << code << ": " << said;
            }
        }
    }
}

} // namespace
