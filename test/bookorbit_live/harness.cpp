// Command-line front end to the BookOrbit protocol libraries, for run_live.py. One command per run: the operation is the
// first argument, its input is JSON on stdin, its result goes to stdout. Not part of the firmware or of ctest.
#include <ArduinoJson.h>

#include <fstream>
#include <iostream>
#include <iterator>
#include <sstream>
#include <string>

#include "BookOrbitBookmarks.h"
#include "BookOrbitHighlights.h"
#include "BookOrbitStats.h"
#include "HighlightResolver.h"

namespace bb = bookorbitbookmarks;
namespace bh = bookorbithighlights;
namespace bs = bookorbitstats;

int main(int argc, char** argv) {
  if (argc < 2) return 2;
  const std::string op = argv[1];
  const std::string input((std::istreambuf_iterator<char>(std::cin)), std::istreambuf_iterator<char>());
  JsonDocument in;
  if (deserializeJson(in, input) != DeserializationError::Ok) return 2;
  const std::string device = in["device"] | "";
  const std::string model = in["model"] | "";
  const std::string hash = in["hash"] | "";
  const int64_t now = in["now"] | 0LL;
  JsonDocument out;

  if (op == "resolve") {
    std::ifstream file(in["file"] | "", std::ios::binary);
    std::stringstream all;
    all << file.rdbuf();
    const std::string xml = all.str();
    bh::TextRange range;
    const bool ok = bh::resolveHighlight(
        [&xml](const bh::ChapterSink& sink) { return sink(reinterpret_cast<const uint8_t*>(xml.data()), xml.size()); },
        in["spine"] | 0, in["fraction"] | 0.0f, in["text"] | "", range);
    out["ok"] = ok;
    out["pos0"] = range.pos0;
    out["pos1"] = range.pos1;
    out["text"] = range.text;
  } else if (op == "identity") {
    out["key"] = bb::identityKey(in["datetime"] | "", in["pos"] | "");
    out["datetime"] = bb::formatDateTime(in["epoch"] | 0LL);
  } else if (op == "bookmarks") {
    std::vector<bb::Change> changes;
    for (JsonObjectConst c : in["changes"].as<JsonArrayConst>()) {
      changes.push_back({c["datetime"] | "", c["pos"] | "", c["chapter"] | ""});
    }
    std::vector<bb::Key> keys;
    for (JsonObjectConst k : in["keys"].as<JsonArrayConst>()) keys.push_back({k["k"] | "", k["dt"] | ""});
    std::cout << bb::buildExchangeBody(device, model, now, hash, in["sidecar"] | "", changes,
                                       in["keys"].is<JsonArrayConst>() ? &keys : nullptr);
    return 0;
  } else if (op == "bookmarks-reply") {
    const bb::ExchangeReply r = bb::parseExchangeReply(in["body"] | "", hash);
    out["parsed"] = r.parsed;
    out["unmatched"] = r.unmatched;
    JsonArray adds = out["adds"].to<JsonArray>();
    for (const auto& a : r.adds) {
      JsonObject o = adds.add<JsonObject>();
      o["serverId"] = a.serverId;
      o["pos"] = a.pos;
      o["title"] = a.title;
    }
    JsonArray del = out["deletes"].to<JsonArray>();
    for (const auto& d : r.deletes) {
      JsonObject o = del.add<JsonObject>();
      o["serverId"] = d.serverId;
      o["key"] = d.key;
    }
  } else if (op == "bookmarks-ack") {
    std::vector<bb::Applied> applied;
    for (JsonObjectConst a : in["applied"].as<JsonArrayConst>()) {
      applied.push_back({a["serverId"] | 0U, false, a["key"] | "", a["datetime"] | "", a["pos"] | ""});
    }
    std::vector<uint32_t> deleted;
    for (JsonVariantConst d : in["deleted"].as<JsonArrayConst>()) deleted.push_back(d.as<uint32_t>());
    std::cout << bb::buildAckBody(device, model, now, hash, applied, deleted);
    return 0;
  } else if (op == "highlights") {
    std::vector<bh::Change> changes;
    for (JsonObjectConst c : in["changes"].as<JsonArrayConst>()) {
      changes.push_back(
          {c["datetime"] | "", c["pos0"] | "", c["pos1"] | "", c["text"] | "", c["chapter"] | ""});
    }
    std::cout << bh::buildExchangeBody(device, model, now, hash, in["sidecar"] | "", changes);
    return 0;
  } else if (op == "highlights-reply") {
    bh::ReplyReader reader(hash);
    const std::string body = in["body"] | "";
    // Fed in small pieces, as it arrives on the device.
    for (size_t at = 0; at < body.size(); at += 37) {
      reader.feed(reinterpret_cast<const uint8_t*>(body.data()) + at, std::min<size_t>(37, body.size() - at));
    }
    const bh::Reply r = reader.take();
    out["complete"] = r.complete;
    out["unmatched"] = r.unmatched;
    auto list = [&out](const char* name, const std::vector<bh::Incoming>& items) {
      JsonArray a = out[name].to<JsonArray>();
      for (const auto& i : items) {
        JsonObject o = a.add<JsonObject>();
        o["serverId"] = i.serverId;
        o["version"] = i.version;
        o["datetime"] = i.datetime;
        o["datetimeUpdated"] = i.datetimeUpdated;
        o["key"] = i.key;
        o["pos0"] = i.pos0;
        o["text"] = i.text;
        o["color"] = i.color;
        o["note"] = i.note;
      }
    };
    list("adds", r.adds);
    list("edits", r.edits);
    list("deletes", r.deletes);
  } else if (op == "highlights-ack") {
    std::vector<bh::AckApplied> applied;
    for (JsonObjectConst a : in["applied"].as<JsonArrayConst>()) {
      applied.push_back({a["serverId"] | 0U, a["version"] | 0U, a["datetimeUpdated"] | ""});
    }
    std::vector<uint32_t> deleted;
    for (JsonVariantConst d : in["deleted"].as<JsonArrayConst>()) deleted.push_back(d.as<uint32_t>());
    std::cout << bh::buildAckBody(device, model, now, hash, applied, deleted);
    return 0;
  } else if (op == "stats") {
    std::vector<bs::Event> events;
    for (JsonObjectConst e : in["events"].as<JsonArrayConst>()) {
      events.push_back({e["start"] | 0U, e["secs"] | 0U, static_cast<uint16_t>(e["bp"] | 0)});
    }
    std::cout << bs::buildPageStatsBody(device, model, now, hash, events);
    return 0;
  } else if (op == "sweep") {
    std::cout << bs::buildSweepBody(device, model, now, 1, in["uploaded"] | 0U, 0);
    return 0;
  } else {
    return 2;
  }
  serializeJson(out, std::cout);
  return 0;
}
