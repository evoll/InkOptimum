#include <ArduinoJson.h>
#include <gtest/gtest.h>

#include <algorithm>

#include "BookOrbitHighlights.h"
#include "ClippingNotes.h"
#include "HighlightResolver.h"

namespace bh = bookorbithighlights;

namespace {
bh::ChapterFeeder chunked(const std::string& xml, size_t chunk = 7) {
  return [xml, chunk](const bh::ChapterSink& sink) {
    for (size_t i = 0; i < xml.size(); i += chunk) {
      if (!sink(reinterpret_cast<const uint8_t*>(xml.data()) + i, std::min(chunk, xml.size() - i))) return false;
    }
    return true;
  };
}

const std::string kChapter =
    "<?xml version=\"1.0\"?><html xmlns=\"http://www.w3.org/1999/xhtml\"><head><title>T</title></head><body>"
    "<div><p>Первый абзац книги.</p>\n<p>Он   <em>очень</em> длинный и well-known текст, а также пере\xC2\xADнос.</p>"
    "<p>Повтор повтор. Конец.</p><p>Ещё немного слов между ними, чтобы было далеко.</p><p>Повтор повтор.</p></div>"
    "</body></html>";

std::vector<std::string> split(const std::string& s) {
  std::vector<std::string> out;
  size_t from = 0;
  while (from < s.size()) {
    size_t to = s.find(' ', from);
    if (to == std::string::npos) to = s.size();
    out.push_back(s.substr(from, to - from));
    from = to + 1;
  }
  return out;
}

bh::Reply read(const std::string& json, size_t chunk = 5) {
  bh::ReplyReader reader("0123456789abcdef0123456789abcdef");
  for (size_t i = 0; i < json.size(); i += chunk) {
    reader.feed(reinterpret_cast<const uint8_t*>(json.data()) + i, std::min(chunk, json.size() - i));
  }
  return reader.take();
}
}  // namespace

TEST(HighlightResolver, FindsTextInsideInlineMarkup) {
  bh::TextRange r;
  ASSERT_TRUE(bh::resolveHighlight(chunked(kChapter), 7, 0.0f, "очень длинный", r));
  EXPECT_EQ(r.pos0, "/body/DocFragment[8]/body/div[1]/p[2]/em[1]/text()[1].0");
  EXPECT_EQ(r.pos1, "/body/DocFragment[8]/body/div[1]/p[2]/text()[2].8");
  EXPECT_EQ(r.text, "очень длинный");
}

TEST(HighlightResolver, ToleratesLineBreakHyphensAndSoftHyphens) {
  bh::TextRange r;
  ASSERT_TRUE(bh::resolveHighlight(chunked(kChapter), 0, 0.0f, "well-\nknown текст, а также пе-\nренос.", r));
  EXPECT_EQ(r.pos0.find("/body/DocFragment[1]/body/div[1]/p[2]/text()[2]."), 0u);
  EXPECT_NE(r.text.find("well-known"), std::string::npos);
}

TEST(HighlightResolver, SpansParagraphs) {
  bh::TextRange r;
  ASSERT_TRUE(bh::resolveHighlight(chunked(kChapter), 0, 0.0f, "книги. Он очень", r));
  EXPECT_NE(r.pos0.find("/p[1]/"), std::string::npos);
  EXPECT_NE(r.pos1.find("/p[2]/em[1]/"), std::string::npos);
  EXPECT_EQ(r.text, "книги.\nОн очень");
}

TEST(HighlightResolver, FractionChoosesBetweenRepeats) {
  bh::TextRange early, late;
  ASSERT_TRUE(bh::resolveHighlight(chunked(kChapter), 0, 0.4f, "Повтор повтор.", early));
  ASSERT_TRUE(bh::resolveHighlight(chunked(kChapter), 0, 1.0f, "Повтор повтор.", late));
  EXPECT_NE(early.pos0.find("/p[3]/"), std::string::npos);
  EXPECT_NE(late.pos0.find("/p[5]/"), std::string::npos);
}

TEST(HighlightResolver, ReportsMissingAndBrokenChapters) {
  bh::TextRange r;
  EXPECT_FALSE(bh::resolveHighlight(chunked(kChapter), 0, 0.5f, "такого здесь нет", r));
  EXPECT_FALSE(bh::resolveHighlight(chunked("<html><body><p>x</oops>"), 0, 0.5f, "y", r));
  EXPECT_FALSE(bh::resolveHighlight(chunked(kChapter), 0, 0.5f, "  \n ", r));
}

TEST(FindOnPage, WholeStartEndAndInside) {
  const auto page = split("Alpha beta gamma delta epsilon zeta eta theta iota kappa");
  size_t a = 0, b = 0;
  ASSERT_TRUE(bh::findOnPage("gamma delta", page, a, b));
  EXPECT_EQ(a, 2u);
  EXPECT_EQ(b, 3u);
  ASSERT_TRUE(bh::findOnPage("zeta eta theta iota kappa lambda mu nu", page, a, b));
  EXPECT_EQ(a, 5u);
  EXPECT_EQ(b, 9u);
  ASSERT_TRUE(bh::findOnPage("one two Alpha beta gamma delta epsilon", page, a, b));
  EXPECT_EQ(a, 0u);
  EXPECT_EQ(b, 4u);
  ASSERT_TRUE(bh::findOnPage("x Alpha beta gamma delta epsilon zeta eta theta iota kappa y", page, a, b));
  EXPECT_EQ(a, 0u);
  EXPECT_EQ(b, 9u);
  EXPECT_FALSE(bh::findOnPage("kappa lambda", page, a, b));  // too short an overlap to trust
  EXPECT_FALSE(bh::findOnPage("omega", page, a, b));
}

TEST(FindOnPage, HyphenatedWordsOnThePage) {
  size_t a = 0, b = 0;
  ASSERT_TRUE(bh::findOnPage("an exceptional day", split("It was an excep- tional day indeed"), a, b));
  EXPECT_EQ(a, 2u);
  EXPECT_EQ(b, 5u);
}

TEST(Sidecar, RoundTripsAndRejectsDamage) {
  std::vector<bh::Record> records{{3, 42, bh::textHash("abc"), 1760000000, true, "/body/DocFragment[4]/body/p[1]/text()[1].0"}};
  const std::string blob = bh::serializeSidecar(records);
  bool ok = false;
  const auto back = bh::parseSidecar(blob, ok);
  ASSERT_TRUE(ok);
  ASSERT_EQ(back.size(), 1u);
  EXPECT_EQ(back[0].pos0, records[0].pos0);
  EXPECT_TRUE(back[0].sent);
  EXPECT_EQ(bh::findRecord(back, 3, 42, bh::textHash("abc")), 0);
  EXPECT_EQ(bh::findByKey(back, bh::recordKey(records[0])), 0);
  bh::parseSidecar(blob.substr(0, blob.size() - 2), ok);
  EXPECT_FALSE(ok);
  bh::parseSidecar("", ok);
  EXPECT_TRUE(ok);
}

TEST(ReplyReader, TakesEntriesAndFlags) {
  const std::string json =
      R"({"results":[{"hash":"0123456789abcdef0123456789abcdef","applied":{"new":1},"toApply":{)"
      R"("add":[{"serverId":5,"version":2,"datetime":"2026-10-01 10:00:00","pos0":"/body/DocFragment[2]/body/p/text().0",)"
      R"("pos1":"x","text":"say \"{hi}\" [now], \u0434\u0430","note":null,"nested":{"a":[1,2]}}],)"
      R"("edit":[{"serverId":6,"version":3,"key":"k6","datetimeUpdated":"2026-10-02 10:00:00","text":"new"}],)"
      R"("delete":[{"serverId":7,"key":"k7","datetime":"2026-10-01 10:00:00"}]},"more":false,"skippedNoPosition":0}],)"
      R"("unmatched":[],"positionIncompatible":[]})";
  for (const size_t chunk : {1u, 5u, 4096u}) {
    const auto r = read(json, chunk);
    ASSERT_TRUE(r.complete);
    EXPECT_FALSE(r.unmatched);
    EXPECT_FALSE(r.more);
    ASSERT_EQ(r.adds.size(), 1u);
    EXPECT_EQ(r.adds[0].serverId, 5u);
    EXPECT_EQ(r.adds[0].version, 2u);
    EXPECT_EQ(r.adds[0].text, "say \"{hi}\" [now], да");
    ASSERT_EQ(r.edits.size(), 1u);
    EXPECT_EQ(r.edits[0].datetimeUpdated, "2026-10-02 10:00:00");
    ASSERT_EQ(r.deletes.size(), 1u);
    EXPECT_EQ(r.deletes[0].key, "k7");
  }
}

TEST(ReplyReader, UnmatchedMoreTruncatedAndOversized) {
  EXPECT_TRUE(read(R"({"results":[],"unmatched":["0123456789abcdef0123456789abcdef"]})").unmatched);
  EXPECT_TRUE(read(R"({"results":[{"more":true}]})").more);
  EXPECT_TRUE(read(R"({"results":[{"skippedNoPosition":2}]})").more);
  EXPECT_FALSE(read(R"({"results":[{"toApply":{"add":[)").complete);
  EXPECT_FALSE(read(R"({"message":"Bad Request"})").complete);
  const std::string big = R"({"results":[{"toApply":{"add":[{"serverId":1,"pos0":"p","text":")" + std::string(20000, 'a') +
                          R"("},{"serverId":2,"version":1,"pos0":"p","text":"small"}]}}]})";
  const auto r = read(big, 512);
  ASSERT_TRUE(r.complete);
  EXPECT_TRUE(r.more);
  ASSERT_EQ(r.adds.size(), 1u);
  EXPECT_EQ(r.adds[0].serverId, 2u);
}

TEST(Bodies, ExchangeNeverClaimsACompleteKeyList) {
  const auto body = bh::buildExchangeBody("inkopt-1", "X4", 1760000000, "h", "new",
                                          {{"2026-10-01 10:00:00", "a", "b", "text", "Ch"}});
  JsonDocument d;
  ASSERT_EQ(deserializeJson(d, body), DeserializationError::Ok);
  EXPECT_FALSE(d["books"][0]["keysComplete"].as<bool>());
  EXPECT_EQ(d["books"][0]["keys"].as<JsonArray>().size(), 0u);
  EXPECT_STREQ(d["books"][0]["changes"][0]["drawer"], "lighten");
  EXPECT_EQ(bh::buildAckBody("i", "m", 1, "h", {}, {}), "");
}

TEST(ClippingNotes, RoundTripAndRemoval) {
  std::vector<clippingnotes::Note> notes;
  EXPECT_TRUE(clippingnotes::set(notes, {1, 100, 7, "green", "Первая\nзаметка"}));
  EXPECT_TRUE(clippingnotes::set(notes, {2, 200, 8, "", "second"}));
  auto back = clippingnotes::parse(clippingnotes::serialize(notes));
  ASSERT_EQ(back.size(), 2u);
  EXPECT_EQ(back[0].note, "Первая\nзаметка");
  EXPECT_EQ(back[0].color, "green");
  EXPECT_TRUE(clippingnotes::set(back, {1, 100, 7, "", ""}));
  EXPECT_EQ(back.size(), 1u);
}

TEST(ClippingNotes, LimitsAndDamage) {
  std::vector<clippingnotes::Note> notes;
  EXPECT_TRUE(clippingnotes::set(notes, {1, 1, 1, "", std::string(5000, 'x')}));
  EXPECT_EQ(notes[0].note.size(), clippingnotes::kMaxNote);
  size_t stored = 1;
  while (clippingnotes::set(notes, {1, static_cast<uint32_t>(stored + 1), 1, "", std::string(1000, 'y')})) ++stored;
  EXPECT_LE(clippingnotes::serialize(notes).size(), clippingnotes::kMaxFile);
  std::string blob = clippingnotes::serialize(notes);
  EXPECT_EQ(clippingnotes::parse(blob.substr(0, blob.size() - 3)).size(), stored - 1);
  EXPECT_TRUE(clippingnotes::parse("junk").empty());
}

TEST(BookOrbitHighlights, ReplyCarriesColourAndNote) {
  const std::string hash(32, 'a');
  const std::string body = "{\"results\":[{\"hash\":\"" + hash +
                           "\",\"toApply\":{\"add\":[{\"serverId\":3,\"version\":1,\"datetime\":\"2026-12-24 10:00:00\","
                           "\"pos0\":\"/p\",\"text\":\"t\",\"color\":\"blue\",\"note\":\"n\"}],\"edit\":[],\"delete\":[]},"
                           "\"more\":false}],\"unmatched\":[]}";
  bookorbithighlights::ReplyReader reader(hash);
  reader.feed(reinterpret_cast<const uint8_t*>(body.data()), body.size());
  const auto reply = reader.take();
  ASSERT_EQ(reply.adds.size(), 1u);
  EXPECT_EQ(reply.adds[0].color, "blue");
  EXPECT_EQ(reply.adds[0].note, "n");
}
