#include <gtest/gtest.h>

#include "BookOrbitBookmarks.h"

using namespace bookorbitbookmarks;

TEST(BookOrbitBookmarks, Md5KnownVectors) {
  EXPECT_EQ(md5Hex(""), "d41d8cd98f00b204e9800998ecf8427e");
  EXPECT_EQ(md5Hex("abc"), "900150983cd24fb0d6963f7d28e17f72");
  EXPECT_EQ(md5Hex("The quick brown fox jumps over the lazy dog"), "9e107d9d372bb6826bd81d3542a419d6");
  // Longer than one block and than the padding boundary (55/56/64 bytes).
  EXPECT_EQ(md5Hex(std::string(55, 'a')), "ef1772b6dff9a122358552954ad0df65");
  EXPECT_EQ(md5Hex(std::string(56, 'a')), "3b0c8ac703f828b04c6c197006d17218");
  EXPECT_EQ(md5Hex(std::string(64, 'a')), "014842d480b571495a4a0363793f7367");
  EXPECT_EQ(md5Hex(std::string(1000, 'a')), "cabe45dcc9ae5b66ba86600cca6b8ba8");
}

TEST(BookOrbitBookmarks, IdentityKeyJoinsWithPipe) {
  EXPECT_EQ(identityKey("2026-12-14 10:00:00", "/body/DocFragment[3]/body/p[2]/text().0"),
            md5Hex("2026-12-14 10:00:00|/body/DocFragment[3]/body/p[2]/text().0"));
  EXPECT_EQ(identityKey("", "x"), "");
  EXPECT_EQ(identityKey("2026-12-14 10:00:00", ""), "");
}

TEST(BookOrbitBookmarks, DateTimeRoundTrip) {
  EXPECT_EQ(formatDateTime(1800000000), "2027-01-15 08:00:00");
  int64_t e = 0;
  ASSERT_TRUE(parseDateTime("2027-01-15 08:00:00", e));
  EXPECT_EQ(e, 1800000000);
  for (const int64_t t : {951782400LL, 1735689599LL, 1767225600LL, 1800000001LL}) {
    int64_t back = 0;
    ASSERT_TRUE(parseDateTime(formatDateTime(t), back));
    EXPECT_EQ(back, t);
  }
  EXPECT_FALSE(parseDateTime("2027-01-15T08:00:00", e));
  EXPECT_FALSE(parseDateTime("2027-13-15 08:00:00", e));
  EXPECT_FALSE(parseDateTime("", e));
}

TEST(BookOrbitBookmarks, QuantizeBounds) {
  EXPECT_EQ(quantize(-1.0f), 0);
  EXPECT_EQ(quantize(0.0f), 0);
  EXPECT_EQ(quantize(0.5f), 5000);
  EXPECT_EQ(quantize(1.0f), 10000);
  EXPECT_EQ(quantize(7.0f), 10000);
}

namespace {
Record rec(uint16_t spine, uint16_t pq, uint32_t epoch, bool sent, const std::string& pos) {
  Record r;
  r.spine = spine;
  r.progressQ = pq;
  r.epoch = epoch;
  r.sent = sent;
  r.pos = pos;
  return r;
}
}  // namespace

TEST(BookOrbitBookmarks, SidecarRoundTripAndPut) {
  std::vector<Record> v;
  ASSERT_TRUE(putRecord(v, rec(2, 1234, 1800000000, false, "/body/DocFragment[3]/body/p[1]/text().0")));
  ASSERT_TRUE(putRecord(v, rec(5, 0, 1800000100, true, "/body/DocFragment[6]/body/p[9]/text().12")));
  ASSERT_TRUE(putRecord(v, rec(2, 1234, 1800000000, true, "/body/DocFragment[3]/body/p[1]/text().0")));  // replaces
  ASSERT_EQ(v.size(), 2u);
  bool ok = false;
  const auto back = parseSidecar(serializeSidecar(v), ok);
  ASSERT_TRUE(ok);
  ASSERT_EQ(back.size(), 2u);
  EXPECT_TRUE(back[0].sent);
  EXPECT_EQ(back[1].pos, "/body/DocFragment[6]/body/p[9]/text().12");
  EXPECT_EQ(findRecord(back, 5, 0), 1);
  EXPECT_EQ(findRecord(back, 5, 1), -1);
}

TEST(BookOrbitBookmarks, SidecarRejectsBadInput) {
  bool ok = true;
  EXPECT_TRUE(parseSidecar("", ok).empty());
  EXPECT_TRUE(ok);  // an empty blob is a valid empty sidecar
  parseSidecar("JUNKJUNK", ok);
  EXPECT_FALSE(ok);
  std::vector<Record> v{rec(1, 1, 1800000000, false, "/body/x")};
  std::string blob = serializeSidecar(v);
  parseSidecar(blob.substr(0, blob.size() - 1), ok);
  EXPECT_FALSE(ok);  // torn
  parseSidecar(blob + "x", ok);
  EXPECT_FALSE(ok);  // trailing junk
  std::vector<Record> none;
  EXPECT_FALSE(putRecord(none, rec(1, 1, 5, false, "/body/x")));                      // epoch before 2000
  EXPECT_FALSE(putRecord(none, rec(1, 1, 1800000000, false, "")));                    // no position
  EXPECT_FALSE(putRecord(none, rec(1, 1, 1800000000, false, std::string(401, 'a'))));  // too long
}

TEST(BookOrbitBookmarks, CapIsEnforced) {
  std::vector<Record> v;
  for (size_t i = 0; i < kMaxRecords; ++i) {
    ASSERT_TRUE(putRecord(v, rec(static_cast<uint16_t>(i), 0, 1800000000, false, "/body/x")));
  }
  EXPECT_FALSE(putRecord(v, rec(999, 0, 1800000000, false, "/body/x")));
  EXPECT_TRUE(putRecord(v, rec(3, 0, 1800000001, true, "/body/y")));  // replacing is still fine
}

TEST(BookOrbitBookmarks, OnlyUnsentRecordsAreForgottenWithTheirBookmark) {
  std::vector<Record> v{rec(1, 10, 1800000000, true, "/a"), rec(2, 20, 1800000000, true, "/b"),
                        rec(3, 30, 1800000000, false, "/c")};
  dropUnsentGone(v, {{1, 10}});
  ASSERT_EQ(v.size(), 2u);
  EXPECT_EQ(v[1].spine, 2);  // the server has it: a missing bookmark alone is not a deletion
  EXPECT_FALSE(evictGone(v, {{1, 10}}));
}

TEST(BookOrbitBookmarks, AFullSidecarForgetsGoneRecords) {
  std::vector<Record> v;
  for (size_t i = 0; i < kMaxRecords; ++i) {
    ASSERT_TRUE(putRecord(v, rec(static_cast<uint16_t>(i), 0, 1800000000, true, "/body/x")));
  }
  EXPECT_TRUE(evictGone(v, {{0, 0}}));
  EXPECT_EQ(v.size(), 1u);
}

TEST(BookOrbitBookmarks, DeletionLogRoundTripsAndIgnoresATornLine) {
  const auto refs = parseDeletionLog("1 10\n2 20\n1 10\njunk\n3 3");
  ASSERT_EQ(refs.size(), 2u);
  EXPECT_EQ(serializeDeletionLog(refs), "1 10\n2 20\n");
}

TEST(BookOrbitBookmarks, CompleteFlagIsKeptAndTheOldLayoutIsNotComplete) {
  const std::vector<Record> v{rec(1, 10, 1800000000, true, "/a")};
  bool ok = false;
  bool complete = false;
  parseSidecar(serializeSidecar(v, true), ok, &complete);
  EXPECT_TRUE(ok);
  EXPECT_TRUE(complete);
  std::string old = serializeSidecar(v, true);
  old = "BOB2" + old.substr(5);
  EXPECT_EQ(parseSidecar(old, ok, &complete).size(), 1u);
  EXPECT_TRUE(ok);
  EXPECT_FALSE(complete);
}

TEST(BookOrbitBookmarks, KeyListLeavesOutDeletedBookmarks) {
  const std::vector<Record> v{rec(1, 10, 1800000000, true, "/a"), rec(2, 20, 1800000000, false, "/b")};
  const auto keys = keysWithout(v, {{1, 10}});
  ASSERT_EQ(keys.size(), 1u);
  EXPECT_EQ(keys[0].key, identityKey(keys[0].datetime, "/b"));
  const std::string body = buildExchangeBody("d", "m", 0, std::string(32, 'a'), "known", {}, &keys);
  EXPECT_NE(body.find("\"keysComplete\":true"), std::string::npos);
  EXPECT_NE(body.find(keys[0].key), std::string::npos);
}

TEST(BookOrbitBookmarks, FindByKeyUsesTheMintedIdentity) {
  std::vector<Record> v{rec(1, 10, 1800000000, true, "/body/DocFragment[2]/body/p[1]/text().0")};
  const std::string key = identityKey("2027-01-15 08:00:00", "/body/DocFragment[2]/body/p[1]/text().0");
  EXPECT_EQ(findByKey(v, key), 0);
  EXPECT_EQ(findByKey(v, "00000000000000000000000000000000"), -1);
  EXPECT_EQ(findByKey(v, ""), -1);
}

TEST(BookOrbitBookmarks, ExchangeBodyNeverClaimsCompleteKeys) {
  const std::string hash = "0123456789abcdef0123456789abcdef";
  const std::string body = buildExchangeBody("inkopt-aa", "X4", 1800000000, hash, "new",
                                             {{"2027-01-15 08:00:00", "/body/DocFragment[2]/body/p[1]/text().0", "Ch 1"}});
  EXPECT_EQ(body,
            "{\"deviceId\":\"inkopt-aa\",\"deviceModel\":\"X4\",\"pluginVersion\":\"inkoptimum-bo-1\","
            "\"deviceTime\":\"2027-01-15 08:00:00\",\"books\":[{\"hash\":\"0123456789abcdef0123456789abcdef\","
            "\"keysComplete\":false,\"keys\":[],\"sidecarState\":\"new\",\"changes\":[{\"datetime\":\"2027-01-15 "
            "08:00:00\",\"pos\":\"/body/DocFragment[2]/body/p[1]/text().0\",\"chapter\":\"Ch 1\"}]}]}");
  const std::string plain = buildExchangeBody("d", "m", 0, hash, "", {});
  EXPECT_EQ(plain.find("sidecarState"), std::string::npos);
  EXPECT_EQ(plain.find("deviceTime"), std::string::npos);
  EXPECT_NE(plain.find("\"keysComplete\":false"), std::string::npos);
}

TEST(BookOrbitBookmarks, ParsesAReply) {
  const std::string hash = "0123456789abcdef0123456789abcdef";
  const std::string reply =
      "{\"results\":[{\"more\":true,\"toApply\":{\"add\":[{\"serverId\":7,\"pos\":\"/body/DocFragment[4]/body/p[2]/"
      "text().0\",\"title\":\"Part 4\",\"pageno\":12},{\"serverId\":0,\"pos\":\"/x\"},{\"serverId\":9,\"pos\":\"\"}],"
      "\"delete\":[{\"serverId\":8,\"key\":\"ffffffffffffffffffffffffffffffff\"}]}}]}";
  const auto r = parseExchangeReply(reply, hash);
  ASSERT_TRUE(r.parsed);
  EXPECT_FALSE(r.unmatched);
  EXPECT_TRUE(r.more);
  ASSERT_EQ(r.adds.size(), 1u);  // entries without id or position are ignored
  EXPECT_EQ(r.adds[0].serverId, 7u);
  EXPECT_EQ(r.adds[0].title, "Part 4");
  ASSERT_EQ(r.deletes.size(), 1u);
  EXPECT_EQ(r.deletes[0].serverId, 8u);

  const auto unmatched = parseExchangeReply("{\"unmatched\":[\"" + hash + "\"],\"results\":[]}", hash);
  EXPECT_TRUE(unmatched.parsed);
  EXPECT_TRUE(unmatched.unmatched);
  EXPECT_TRUE(unmatched.adds.empty());
  EXPECT_FALSE(parseExchangeReply("not json", hash).parsed);
  EXPECT_TRUE(parseExchangeReply("{}", hash).adds.empty());
}

TEST(BookOrbitBookmarks, AckBody) {
  const std::string hash = "0123456789abcdef0123456789abcdef";
  EXPECT_EQ(buildAckBody("d", "m", 0, hash, {}, {}), "");
  Applied ok;
  ok.serverId = 7;
  ok.key = std::string(32, 'a');
  ok.datetime = "2027-01-15 08:00:00";
  ok.pos = "/body/x";
  Applied bad;
  bad.serverId = 9;
  bad.failed = true;
  const std::string body = buildAckBody("d", "m", 0, hash, {ok, bad}, {8});
  EXPECT_NE(body.find("{\"serverId\":7,\"status\":\"applied\",\"key\":\"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\","
                      "\"datetime\":\"2027-01-15 08:00:00\",\"pos\":\"/body/x\"}"),
            std::string::npos);
  EXPECT_NE(body.find("{\"serverId\":9,\"status\":\"failed\"}"), std::string::npos);
  EXPECT_NE(body.find("\"deleted\":[{\"serverId\":8,\"status\":\"applied\"}]"), std::string::npos);
}
