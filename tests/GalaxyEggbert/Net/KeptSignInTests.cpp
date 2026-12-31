#include <GalaxyEggbert/Net/KeptSignIn.hpp>

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>

using GalaxyEggbert::Net::Server::KeptSignIn;

namespace
{
    const std::string kServer = "https://games.example.org/cna/v1";
    const std::string kToken(64, 'c');

    class KeptSignInTests : public testing::Test
    {
    protected:
        KeptSignInTests()
        {
            std::filesystem::remove_all(folder_);
            std::filesystem::create_directories(folder_);
        }
        ~KeptSignInTests() override { std::filesystem::remove_all(folder_); }

        const std::filesystem::path folder_ =
            std::filesystem::path(testing::TempDir()) /
            (std::string("kept-") + testing::UnitTest::GetInstance()->current_test_info()->name());
        const std::filesystem::path file_ = folder_ / "server-signin";
    };
}

TEST_F(KeptSignInTests, IsThereAtTheNextStart)
{
    EXPECT_EQ(KeptSignIn(file_).Load(kServer), "");
    KeptSignIn(file_).Save(kServer, kToken);
    EXPECT_EQ(KeptSignIn(file_).Load(kServer), kToken);
}

TEST_F(KeptSignInTests, IsForTheServerThatGaveIt)
{
    KeptSignIn(file_).Save(kServer, kToken);
    EXPECT_EQ(KeptSignIn(file_).Load("https://other.example.org/cna/v1"), "");
}

TEST_F(KeptSignInTests, IsReplacedAndForgotten)
{
    KeptSignIn kept(file_);
    kept.Save(kServer, kToken);
    kept.Save(kServer, std::string(64, 'd'));
    EXPECT_EQ(kept.Load(kServer), std::string(64, 'd'));
    kept.Save(kServer, {});
    EXPECT_EQ(kept.Load(kServer), "");
}

TEST_F(KeptSignInTests, OneGameHasItAtATime)
{
    std::optional<KeptSignIn> first(file_);
    first->Save(kServer, kToken);
    {
        KeptSignIn second(file_);
        EXPECT_EQ(second.Load(kServer), "");
        second.Save(kServer, "other");
    }
    EXPECT_EQ(first->Load(kServer), kToken);
    first.reset();
    EXPECT_EQ(KeptSignIn(file_).Load(kServer), kToken);
}

TEST_F(KeptSignInTests, ADamagedFileIsNoSignIn)
{
    std::ofstream(file_, std::ios::binary) << std::string(5000, '\xff');
    EXPECT_EQ(KeptSignIn(file_).Load(kServer), "");
}

TEST_F(KeptSignInTests, AFileCutShortIsNoSignIn)
{
    KeptSignIn(file_).Save(kServer, kToken);
    std::filesystem::resize_file(file_, std::filesystem::file_size(file_) / 4);
    EXPECT_EQ(KeptSignIn(file_).Load(kServer), "");
}

TEST_F(KeptSignInTests, WithNowhereToKeepItNothingIsKept)
{
    std::ofstream(folder_ / "a file") << "no folder";
    KeptSignIn kept(folder_ / "a file" / "server-signin");
    kept.Save(kServer, kToken);
    EXPECT_EQ(kept.Load(kServer), "");
}

#if defined(_WIN32)
TEST_F(KeptSignInTests, CannotBeReadInTheFile)
{
    KeptSignIn(file_).Save(kServer, kToken);
    std::ifstream in(file_, std::ios::binary);
    const std::string content{std::istreambuf_iterator<char>(in), {}};
    EXPECT_FALSE(content.empty());
    EXPECT_EQ(content.find(kToken), std::string::npos);
}
#else
TEST_F(KeptSignInTests, IsForThisUserAlone)
{
    KeptSignIn(file_).Save(kServer, kToken);
    EXPECT_EQ(std::filesystem::status(file_).permissions(),
              std::filesystem::perms::owner_read | std::filesystem::perms::owner_write);
}
#endif
