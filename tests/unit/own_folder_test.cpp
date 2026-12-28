// ORION Media Center - Tests: a temporary folder of the run's own, gone when the tests end.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include <gtest/gtest.h>

#include <cstdlib>
#include <filesystem>
#include <string>
#include <system_error>

namespace
{

// Tests name folders of their own under the system's temporary one, and clear
// them away before they use them: what the last run wrote stayed there for
// good. This run's are all in one folder that goes with it, so nothing is
// left behind, and two runs at once never meet.
class OwnFolder : public ::testing::Environment
{
  public:
    void SetUp() override
    {
        const char *before = std::getenv("TMPDIR");
        had_one_ = before != nullptr;
        before_ = had_one_ ? before : "";
        std::string name = (std::filesystem::temp_directory_path() / "orion-tests-XXXXXX").string();
        if (::mkdtemp(name.data()) == nullptr)
            return; // the system's own, then
        folder_ = name;
        ::setenv("TMPDIR", folder_.c_str(), 1);
    }
    void TearDown() override
    {
        if (folder_.empty())
            return;
        std::error_code failed;
        std::filesystem::remove_all(folder_, failed);
        folder_.clear();
        // Run again by --gtest_repeat, it is made anew in the system's.
        if (had_one_)
            ::setenv("TMPDIR", before_.c_str(), 1);
        else
            ::unsetenv("TMPDIR");
    }

  private:
    std::string folder_;
    std::string before_;
    bool had_one_ = false;
};

const ::testing::Environment *const kOwnFolder = ::testing::AddGlobalTestEnvironment(new OwnFolder);

// Both ways the tests ask for a place of theirs lead into it.
TEST(OwnFolder, HoldsWhatTheTestsWrite)
{
    const std::string folder = std::filesystem::temp_directory_path().string();
    EXPECT_NE(folder.find("/orion-tests-"), std::string::npos) << folder;
    EXPECT_EQ(::testing::TempDir().rfind(folder, 0), 0u) << ::testing::TempDir();
}

} // namespace
