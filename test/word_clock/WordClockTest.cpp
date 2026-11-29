#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "WordClock.h"

namespace {
// The lit words of a time, read back off the grid in reading order.
std::string phrase(const int hour, const int minute) {
  const auto frame = word_clock::at(hour, minute);
  std::vector<word_clock::Span> spans(frame.spans.begin(), frame.spans.begin() + frame.spanCount);
  std::string out;
  const auto& rows = word_clock::rows();
  for (const auto& s : spans) {
    const std::string& row = rows[s.row];
    size_t offset = 0;
    int col = 0;
    std::string word;
    while (offset < row.size()) {
      const size_t start = offset++;
      while (offset < row.size() && (static_cast<unsigned char>(row[offset]) & 0xC0) == 0x80) ++offset;
      if (col >= s.column && col < s.column + s.length) word += row.substr(start, offset - start);
      ++col;
    }
    if (!out.empty()) out += ' ';
    out += word;
  }
  return out;
}
}  // namespace

TEST(WordClock, GridIsRectangular) {
  for (const auto& row : word_clock::rows()) EXPECT_EQ(word_clock::detail::letters(row), word_clock::kColumns);
}

TEST(WordClock, ExactHours) {
  EXPECT_EQ(phrase(1, 0), "РОВНО ОДИН ЧАС");
  EXPECT_EQ(phrase(14, 0), "РОВНО ДВА ЧАСА");
  EXPECT_EQ(phrase(17, 0), "РОВНО ПЯТЬ ЧАСОВ");
  EXPECT_EQ(phrase(0, 0), "РОВНО ДВЕНАДЦАТЬ ЧАСОВ");
}

TEST(WordClock, FirstHalfNamesNextHourGenitive) {
  EXPECT_EQ(phrase(5, 5), "ПЯТЬ МИНУТ ШЕСТОГО");
  EXPECT_EQ(phrase(5, 10), "ДЕСЯТЬ МИНУТ ШЕСТОГО");
  EXPECT_EQ(phrase(5, 15), "ЧЕТВЕРТЬ ШЕСТОГО");
  EXPECT_EQ(phrase(5, 25), "ДВАДЦАТЬ ПЯТЬ МИНУТ ШЕСТОГО");
  EXPECT_EQ(phrase(5, 30), "ПОЛОВИНА ШЕСТОГО");
}

TEST(WordClock, SecondHalfCountsDownToNextHour) {
  EXPECT_EQ(phrase(5, 35), "БЕЗ ДВАДЦАТИ ПЯТИ МИНУТ ШЕСТЬ");
  EXPECT_EQ(phrase(5, 40), "БЕЗ ДВАДЦАТИ МИНУТ ШЕСТЬ");
  EXPECT_EQ(phrase(5, 45), "БЕЗ ЧЕТВЕРТИ ШЕСТЬ");
  EXPECT_EQ(phrase(5, 50), "БЕЗ ДЕСЯТИ МИНУТ ШЕСТЬ");
  EXPECT_EQ(phrase(5, 55), "БЕЗ ПЯТИ МИНУТ ШЕСТЬ");
}

TEST(WordClock, MinuteDotsAndWrap) {
  EXPECT_EQ(word_clock::at(9, 7).minuteDots, 2);
  EXPECT_EQ(word_clock::at(9, 5).minuteDots, 0);
  EXPECT_EQ(phrase(23, 50), "БЕЗ ДЕСЯТИ МИНУТ ДВЕНАДЦАТЬ");
  EXPECT_EQ(phrase(11, 30), "ПОЛОВИНА ДВЕНАДЦАТОГО");
  EXPECT_EQ(phrase(12, 30), "ПОЛОВИНА ПЕРВОГО");
}
