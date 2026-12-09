#include <gtest/gtest.h>

#include <memory>

#include "Vocab.h"

using namespace vocab;

TEST(Vocab, LineRoundTripWithEscapesAndUnicode) {
  Entry e;
  e.id = 42;
  e.word = "ephemeral";
  e.context = "an \"ephemeral\" joy\\ \n\tслово \x01";
  e.bookPath = "/Books/Война и мир.epub";
  e.time = 7;
  const std::string line = makeLine(e);
  EXPECT_EQ(line.find('\n'), std::string::npos);
  Entry back;
  ASSERT_TRUE(parseLine(line, back));
  EXPECT_EQ(back.id, 42u);
  EXPECT_EQ(back.word, e.word);
  EXPECT_EQ(back.context, e.context);
  EXPECT_EQ(back.bookPath, e.bookPath);
  EXPECT_EQ(back.time, 7u);
}

TEST(Vocab, ParseRejectsGarbageAndTruncatedLines) {
  Entry e;
  EXPECT_FALSE(parseLine("", e));
  EXPECT_FALSE(parseLine("{\"id\":1,\"word\":\"a\"", e));  // half-written append
  EXPECT_FALSE(parseLine("{\"id\":x}", e));
  EXPECT_FALSE(parseLine("{\"id\":1,\"word\":\"a\",\"context\":\"b\",\"bookPath\":\"c\",\"time\":1", e));
  EXPECT_TRUE(parseLine("{\"id\":1,\"word\":\"a\",\"context\":\"b\",\"bookPath\":\"c\",\"time\":1}", e));
}

TEST(Vocab, LimitsAreAppliedOnACharacterBoundary) {
  Entry e;
  e.id = 1;
  for (int i = 0; i < 100; ++i) e.word += "\xD0\xB0";     // 200 bytes of "а"
  for (int i = 0; i < 400; ++i) e.context += "\xD1\x8F";  // 800 bytes
  Entry back;
  ASSERT_TRUE(parseLine(makeLine(e), back));
  EXPECT_LE(back.word.size(), kMaxWordBytes);
  EXPECT_EQ(back.word.size() % 2, 0u);
  EXPECT_LE(back.context.size(), kMaxContextBytes);
  EXPECT_EQ(back.context.size() % 2, 0u);
  EXPECT_EQ(truncateUtf8("абв", 3), "а");
}

TEST(Vocab, ContextWindowAroundTheWord) {
  const std::string text = "The quick brown fox jumps over the lazy dog";
  EXPECT_EQ(contextWindow(text, 4, 5), text);  // short text stays whole
  std::string longText;
  for (int i = 0; i < 100; ++i) longText += "word" + std::to_string(i) + " ";
  const size_t at = longText.find("word50 ");
  const std::string win = contextWindow(longText, at, 6, 120);
  EXPECT_LE(win.size(), 120u);
  EXPECT_NE(win.find("word50"), std::string::npos);
  EXPECT_EQ(win.compare(0, 3, "..."), 0);
  EXPECT_EQ(win.compare(win.size() - 3, 3, "..."), 0);
  EXPECT_EQ(contextWindow("a\nb\tc", 0, 1), "a b c");
  std::string ru;
  for (int i = 0; i < 200; ++i) ru += "слово ";
  const std::string rw = contextWindow(ru, 600, 10, 300);
  EXPECT_LE(rw.size(), 300u);
  Entry e;
  e.id = 1;
  e.context = rw;
  Entry back;
  ASSERT_TRUE(parseLine(makeLine(e), back));
  EXPECT_EQ(back.context, rw);
}

namespace {
LineReader memoryReader(const std::string& data, size_t maxLine = 1024) {
  auto pos = std::make_shared<size_t>(0);
  return LineReader(
      [data, pos](uint8_t* dst, size_t len) -> int {
        const size_t n = std::min(len, data.size() - *pos);
        for (size_t i = 0; i < n; ++i) dst[i] = static_cast<uint8_t>(data[*pos + i]);
        *pos += n;
        return static_cast<int>(n);
      },
      maxLine);
}
}  // namespace

TEST(Vocab, LineReaderSplitsSkipsOversizedAndKeepsLastLine) {
  auto r = memoryReader("one\ntwo\n" + std::string(50, 'x') + "\nthree\nlast-no-newline", 10);
  std::string l;
  ASSERT_TRUE(r.next(l));
  EXPECT_EQ(l, "one");
  ASSERT_TRUE(r.next(l));
  EXPECT_EQ(l, "two");
  ASSERT_TRUE(r.next(l));
  EXPECT_EQ(l, "three");  // the 50-byte line is skipped
  EXPECT_FALSE(r.next(l));  // oversized last line without newline is dropped
  auto r2 = memoryReader("a\nlast");
  ASSERT_TRUE(r2.next(l));
  ASSERT_TRUE(r2.next(l));
  EXPECT_EQ(l, "last");  // short last line without newline is kept
  EXPECT_FALSE(r2.next(l));
}

TEST(Vocab, PageCollectorSinceOffsetLimit) {
  std::vector<Entry> all;
  for (uint32_t id : {2u, 5u, 6u, 9u, 10u, 11u, 15u}) {
    Entry e;
    e.id = id;
    all.push_back(e);
  }
  auto run = [&](uint32_t since, size_t offset, size_t limit) {
    PageCollector c(since, offset, limit);
    for (const auto& e : all) {
      if (!c.add(e)) break;
    }
    return c.finish();
  };
  Page p = run(0, 0, 3);
  ASSERT_EQ(p.items.size(), 3u);
  EXPECT_EQ(p.items[0].id, 2u);
  EXPECT_TRUE(p.more);
  EXPECT_EQ(p.nextOffset, 3u);
  p = run(0, 3, 24);
  ASSERT_EQ(p.items.size(), 4u);
  EXPECT_EQ(p.items[0].id, 9u);
  EXPECT_FALSE(p.more);
  p = run(9, 0, 24);  // offset counts inside the "since" selection
  ASSERT_EQ(p.items.size(), 3u);
  EXPECT_EQ(p.items[0].id, 10u);
  EXPECT_EQ(p.nextOffset, 3u);
  p = run(100, 0, 24);
  EXPECT_TRUE(p.items.empty());
  EXPECT_FALSE(p.more);
}
