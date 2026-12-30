// The models' bones against those of the original library (tests/golden/poses.txt), and the reader of
// the models' descriptions.

#include "Golden.hpp"

#include <GalaxyEggbert/Assets/Json.hpp>
#include <GalaxyEggbert/Assets/SkinnedModel.hpp>

#include <map>
#include <stdexcept>

using namespace GalaxyEggbert;

TEST(SkinnedModels, StandAsTheOriginalLibraryPosedThem)
{
    std::map<std::string, Assets::SkinnedModel> models;
    int checked = 0;
    for (const std::string& line : Golden::Lines("poses.txt"))
    {
        std::istringstream words(line);
        std::string folder;
        std::string clip;
        double seconds = 0.0;
        bool loop = false;
        std::size_t bone = 0;
        words >> folder >> clip >> seconds >> loop >> bone;
        std::vector<float> expected;
        for (float number = 0.0f; words >> number;) expected.push_back(number);

        const auto [model, isNew] =
            models.try_emplace(folder, std::string(MODELS_FOLDER) + "/" + folder + "/avatar.skinnedmodel.json");
        std::vector<Math::Mat4> bones;
        model->second.Pose(clip, seconds, loop, bones);
        ASSERT_LT(bone, bones.size());
        Golden::ExpectSame(expected, {bones[bone].Data(), 16}, line.substr(0, 60));
        ++checked;
    }
    EXPECT_EQ(checked, 72);
}

TEST(SkinnedModels, PartsAreWholeTriangles)
{
    const Assets::SkinnedModel model(std::string(MODELS_FOLDER) + "/blupi/avatar.skinnedmodel.json");
    EXPECT_EQ(model.BoneCount(), 56U);
    for (const Assets::ModelPart& part : model.Parts())
    {
        const Assets::PartGeometry geometry = Assets::ReadPartGeometry(part);
        EXPECT_EQ(geometry.indices.size() % 3, 0U) << part.name;
        for (const std::uint16_t index : geometry.indices) ASSERT_LT(index, geometry.vertices.size()) << part.name;
        for (const Assets::SkinnedVertex& vertex : geometry.vertices)
        {
            ASSERT_LT(vertex.boneIndices[0], model.BoneCount()) << part.name;
        }
    }
}

TEST(SkinnedModels, AMissingFileIsNamed)
{
    try
    {
        const Assets::SkinnedModel model("nowhere/avatar.skinnedmodel.json");
        FAIL() << "no error";
    }
    catch (const std::runtime_error& error)
    {
        EXPECT_NE(std::string(error.what()).find("nowhere"), std::string::npos) << error.what();
    }
}

TEST(Json, Values)
{
    const auto json = Assets::Json::Parse(R"({"name": "K\u00e4se \ud83d\ude00\n", "list": [1, -2.5e1, []], "none": null})");
    EXPECT_EQ(json.Find("name")->String(), "K\xC3\xA4se \xF0\x9F\x98\x80\n");
    EXPECT_EQ(json.Find("list")->Items().size(), 3U);
    EXPECT_EQ(json.Find("list")->Items()[1].Number(), -25.0);
    EXPECT_EQ(json.Find("none"), nullptr);
    EXPECT_EQ(json.StringOr("other", "default"), "default");
    EXPECT_THROW((void)json.Find("name")->Number(), std::runtime_error);
}

TEST(Json, BrokenTextIsRefused)
{
    for (const char* text : {"", "{", "[1,]", "{\"a\" 1}", "\"open", "[1] 2", "nul", "nan", "-inf", "01", "\"\\ud83d\"", "{\"a\":1,}"})
    {
        EXPECT_THROW((void)Assets::Json::Parse(text), std::runtime_error) << text;
    }
    // Deeper than any real file: an error, not a crash.
    EXPECT_THROW((void)Assets::Json::Parse(std::string(100000, '[')), std::runtime_error);
}
