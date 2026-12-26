#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "FontManifest.h"

namespace {
struct StringSource {
  std::string text;
  size_t at = 0;
  int read() { return at < text.size() ? static_cast<unsigned char>(text[at++]) : -1; }
  bool seek(size_t pos) {
    if (pos > text.size()) return false;
    at = pos;
    return true;
  }
  size_t position() const { return at; }
};

// Names of all families, or {"ERR"} when the catalogue is rejected.
std::vector<std::string> names(const std::string& json) {
  StringSource source{json};
  fontmanifest::Reader<StringSource> reader(source);
  if (!reader.openFamilies()) return {"ERR"};
  std::vector<std::string> out;
  for (;;) {
    JsonDocument family;
    bool done = false;
    if (reader.nextFamily(family, done)) return {"ERR"};
    if (done) return out;
    out.push_back(family["name"] | "");
  }
}
}  // namespace

TEST(FontManifest, ReadsHeaderInAnyKeyOrder) {
  StringSource source{R"({"families":[{"name":"A"}],"baseUrl":"https://x/","version":1})"};
  fontmanifest::Reader<StringSource> reader(source);
  JsonDocument header;
  ASSERT_FALSE(reader.readHeader(header));
  EXPECT_EQ(header["version"].as<int>(), 1);
  EXPECT_STREQ(header["baseUrl"], "https://x/");
  EXPECT_TRUE(header["families"].isNull());
}

TEST(FontManifest, WalksFamiliesAndSkipsLookalikes) {
  const std::string json = R"({ "note":"families", "scriptGroups":[{"families":[]}], "s":"a\"families\":[",
    "families" : [ {"name":"A","files":[{"name":"A_12.cpfont"}]} , {"name":"B","description":"}]{"} ] })";
  EXPECT_EQ(names(json), (std::vector<std::string>{"A", "B"}));
}

TEST(FontManifest, EmptyListAndBrokenInput) {
  EXPECT_TRUE(names(R"({"families":[]})").empty());
  EXPECT_EQ(names(R"({"version":1})"), std::vector<std::string>{"ERR"});
  EXPECT_EQ(names(R"({"families":{}})"), std::vector<std::string>{"ERR"});
  EXPECT_EQ(names(R"({"families":[{"name":"A"} {"name":"B"}]})"), std::vector<std::string>{"ERR"});
  EXPECT_EQ(names(R"({"families":[{"name":"A"},{"name":)"), std::vector<std::string>{"ERR"});
}

TEST(FontManifest, UnsupportedScripts) {
  EXPECT_TRUE(fontmanifest::isUnsupportedScript("tamil"));
  EXPECT_FALSE(fontmanifest::isUnsupportedScript("cyrillic"));
  EXPECT_FALSE(fontmanifest::isUnsupportedScript("hebrew"));
  EXPECT_FALSE(fontmanifest::isUnsupportedScript(nullptr));
}

TEST(FontManifest, AssetUrls) {
  EXPECT_EQ(fontmanifest::assetUrl("https://github.com/o/r/releases/download/t/", "Lexend Deca_12.cpfont"),
            "https://github.com/o/r/releases/download/t/Lexend.Deca_12.cpfont");
  EXPECT_EQ(fontmanifest::assetUrl("http://host/f/", "a b#_12.cpfont"), "http://host/f/a%20b%23_12.cpfont");
}
