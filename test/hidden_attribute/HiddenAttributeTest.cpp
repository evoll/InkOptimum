#include <gtest/gtest.h>

#include "Epub/Epub/parsers/HiddenAttribute.h"

using hidden_attribute::skipsElement;

TEST(HiddenAttribute, HidesMarkedElements) {
  const char* atts[] = {"hidden", "hidden", nullptr};
  EXPECT_TRUE(skipsElement("p", atts));
  EXPECT_TRUE(skipsElement("div", atts));
}

TEST(HiddenAttribute, LeavesUnmarkedElementsAndDocumentRoots) {
  const char* plain[] = {"class", "hidden", nullptr};
  const char* marked[] = {"hidden", "", nullptr};
  EXPECT_FALSE(skipsElement("p", plain));
  EXPECT_FALSE(skipsElement("p", nullptr));
  EXPECT_FALSE(skipsElement("body", marked));
}

TEST(HiddenAttribute, KeepsNotesReachable) {
  const char* footnote[] = {"epub:type", "footnote", "hidden", "", nullptr};
  const char* endnotes[] = {"hidden", "", "role", "doc-endnotes", nullptr};
  const char* marked[] = {"hidden", "", nullptr};
  EXPECT_FALSE(skipsElement("div", footnote));
  EXPECT_FALSE(skipsElement("section", endnotes));
  EXPECT_FALSE(skipsElement("aside", marked));
}
