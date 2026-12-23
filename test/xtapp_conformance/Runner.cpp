// Runs the inkemu conformance checks (github.com/ermakov-oleg/inkemu, tests/conformance, MIT) through our XtApp
// runtime and prints which of them pass. Usage: xtapp_conformance <tests/conformance dir> [section...]
// It is a measuring tool, not a gate: the checks pin the official API 2.33 contract, which we only partly implement.
// Supported: expect/errors/log, steps wait|tap|key|answer|observe-less. Checks that need pixels, fixtures, lock-screen
// steps, restart/reload or observe are reported as "skipped".
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

#include "XtApp.h"
#include "XtAppJson.h"

using namespace xtapp;
namespace fs = std::filesystem;

namespace {

struct NullCanvas : Canvas {
  int width() const override { return 480; }
  int height() const override { return 800; }
  void clear(bool) override {}
  void pixel(int, int, bool) override {}
  void fillRect(int, int, int, int, bool) override {}
  void line(int, int, int, int, bool) override {}
  void text(int, int, const char*, int, bool) override {}
  int textWidth(const char* s, int) override { return static_cast<int>(strlen(s)) * 12; }
  int lineHeight(int size) override { return 20 + size * 4; }
};

struct MemEnv : Env {
  std::map<std::string, std::string> pkg, files;
  std::string state;
  bool hasState = false;
  uint32_t now = 1000;
  std::vector<std::string> logs;
  bool readPackage(const std::string& r, std::string& o) override {
    auto it = pkg.find(r);
    if (it == pkg.end()) return false;
    o = it->second;
    return true;
  }
  bool readFile(const std::string& n, std::string& o) override {
    auto it = files.find(n);
    if (it == files.end()) return false;
    o = it->second;
    return true;
  }
  bool writeFile(const std::string& n, const std::string& d) override { files[n] = d; return true; }
  bool removeFile(const std::string& n) override { return files.erase(n) > 0; }
  int64_t fileSize(const std::string& n) override {
    auto it = files.find(n);
    return it == files.end() ? -1 : static_cast<int64_t>(it->second.size());
  }
  std::vector<std::string> listFiles() override {
    std::vector<std::string> v;
    for (auto& kv : files) v.push_back(kv.first);
    return v;
  }
  bool loadState(std::string& o) override { o = state; return hasState; }
  bool saveState(const std::string& d) override { state = d; hasState = true; return true; }
  uint32_t millis() override { return now; }
  int64_t epoch = 1795165200;  // 2026-11-20 09:00:00 UTC
  int64_t epochSec() override { return epoch + (now - 1000) / 1000; }
  void log(int, const std::string& m) override { logs.push_back(m); }
};

std::string slurp(const fs::path& p) {
  std::ifstream f(p, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

bool same(const JValue& a, const JValue& b) {
  if (a.type != b.type) return false;
  switch (a.type) {
    case JValue::Type::Null: return true;
    case JValue::Type::Bool: return a.b == b.b;
    case JValue::Type::Int: return a.i == b.i;
    case JValue::Type::Num: return a.n == b.n;
    case JValue::Type::Str: return a.s == b.s;
    case JValue::Type::Arr:
      if (a.a.size() != b.a.size()) return false;
      for (size_t i = 0; i < a.a.size(); ++i)
        if (!same(a.a[i], b.a[i])) return false;
      return true;
    case JValue::Type::Obj: {
      if (a.o.size() != b.o.size()) return false;
      for (const auto& kv : a.o) {
        const JValue* o = b.get(kv.first.c_str());
        if (!o || !same(kv.second, *o)) return false;
      }
      return true;
    }
  }
  return false;
}

std::string dump(const JValue& v) {
  switch (v.type) {
    case JValue::Type::Null: return "null";
    case JValue::Type::Bool: return v.b ? "true" : "false";
    case JValue::Type::Int: return std::to_string(v.i);
    case JValue::Type::Num: { char b[40]; snprintf(b, sizeof b, "%g", v.n); return b; }
    case JValue::Type::Str: { std::string s = "\""; s += v.s.substr(0, 60); return s + "\""; }
    case JValue::Type::Arr: { std::string s = "["; for (size_t i = 0; i < v.a.size() && i < 6; ++i) s += (i ? "," : "") + dump(v.a[i]); return s + "]"; }
    case JValue::Type::Obj: { std::string s = "{"; size_t i = 0; for (const auto& kv : v.o) { if (i++ >= 6) break; s += (i > 1 ? "," : "") + kv.first + ":" + dump(kv.second); } return s + "}"; }
  }
  return "?";
}

struct Result {
  std::string status;  // ok, FAIL, skipped
  std::string detail;
};

Result runCheck(const fs::path&, const fs::path& lua, const fs::path& prelude) {
  JValue spec;
  std::string err;
  if (!parseJson(slurp(lua.parent_path() / (lua.stem().string() + ".json")), spec, &err)) return {"FAIL", "bad json: " + err};
  for (const char* k : {"pixels", "fixtures"})
    if (const JValue* v = spec.get(k)) {
      if (v->type == JValue::Type::Arr ? !v->a.empty() : !v->o.empty()) return {"skipped", std::string("needs ") + k};
    }
  std::vector<std::string> steps;
  if (const JValue* st = spec.get("steps"))
    for (const auto& s : st->a) {
      const std::string t = s.s;
      if (t.rfind("wait", 0) == 0 || t.rfind("tap", 0) == 0 || t.rfind("key", 0) == 0 || t.rfind("answer", 0) == 0) steps.push_back(t);
      else return {"skipped", "step " + t};
    }
  // manifest: {"app_id":"conformance","entry":"index.lua","api":"2.33","permissions":[]} merged with spec.manifest
  std::string api = "2.33", perms = "[]", extra;
  std::string manifest = R"({"app_id":"conformance","entry":"index.lua","api":"2.33","permissions":)";
  if (const JValue* m = spec.get("manifest")) {
    if (const JValue* p = m->get("permissions")) {
      perms = "[";
      for (size_t i = 0; i < p->a.size(); ++i) perms += (i ? ",\"" : "\"") + p->a[i].s + "\"";
      perms += "]";
    }
    if (m->get("lockscreen")) return {"skipped", "lockscreen"};
    if (m->get("api")) api = m->str("api");
  }
  manifest = R"({"app_id":"conformance","entry":"index.lua","api":")" + api + R"(","permissions":)" + perms + "}";

  MemEnv env;
  NullCanvas cv;
  if (const JValue* st = spec.get("start_time")) {  // "YYYY-MM-DDTHH:MM:SS", read as UTC
    int Y, M, D, h = 0, m = 0, sec = 0;
    if (sscanf(st->s.c_str(), "%d-%d-%dT%d:%d:%d", &Y, &M, &D, &h, &m, &sec) >= 3) {
      const int64_t yy = M <= 2 ? Y - 1 : Y;
      const int64_t era = (yy >= 0 ? yy : yy - 399) / 400;
      const int64_t yoe = yy - era * 400;
      const int64_t doy = (153 * (M + (M > 2 ? -3 : 9)) + 2) / 5 + D - 1;
      const int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
      env.epoch = (era * 146097 + doe - 719468) * 86400 + h * 3600 + m * 60 + sec;
    }
  }
  env.pkg["index.lua"] = slurp(lua);
  env.pkg["conformance.lua"] = slurp(prelude);
  for (const auto& e : fs::directory_iterator(lua.parent_path()))
    if (e.path().extension() == ".lua" && e.path().stem().string().find('.') != std::string::npos &&
        e.path().stem().string().rfind(lua.stem().string() + ".", 0) == 0)
      env.pkg[e.path().filename().string()] = slurp(e.path());
  // "files": {name in the package: helper file next to the check}
  if (const JValue* files = spec.get("files"))
    for (const auto& kv : files->o) {
      const fs::path helper = lua.parent_path() / kv.second.s;
      if (!fs::is_regular_file(helper)) return {"skipped", "needs files"};
      env.pkg[kv.first] = slurp(helper);
    }
  Limits lim;
  lim.memoryBytes = 16u * 1024 * 1024;  // the checks build 1 MiB strings
  App app(env, cv, lim);
  const bool started = app.start(manifest);
  if (started) {
    app.draw();
    for (const auto& s : steps) {
      if (s.rfind("wait", 0) == 0) {
        double n = atof(s.c_str() + 4);
        const char* u = s.c_str() + 4;
        while (*u == ' ') ++u;
        while ((*u >= '0' && *u <= '9') || *u == '.') ++u;
        uint32_t ms = *u == 'm' && u[1] == 's' ? static_cast<uint32_t>(n) : *u == 'm' ? static_cast<uint32_t>(n * 60000) : *u == 'h' ? static_cast<uint32_t>(n * 3600000) : static_cast<uint32_t>(n * 1000);
        env.now += ms;
        app.tick();
      } else if (s.rfind("key", 0) == 0) {
        Event e;
        e.type = Event::Type::Key;
        e.key = s.substr(4);
        e.phase = "down"; app.input(e);
        e.phase = "up"; app.input(e);
      } else if (s.rfind("tap", 0) == 0) {
        Event e;
        e.type = Event::Type::Pointer;
        int x = 0, y = 0;
        sscanf(s.c_str() + 3, "%d %d", &x, &y);
        e.x = e.downX = x; e.y = e.downY = y;
        e.phase = "down"; app.input(e);
        e.phase = "up"; e.gesture = "tap"; app.input(e);
      } else if (s.rfind("answer", 0) == 0) {
        app.answerConfirm(s.find("yes") != std::string::npos);
      }
      app.draw();
    }
  }
  if (getenv("XTCONF_DUMP"))
    for (const auto& l : env.logs) fprintf(stderr, "  log: %s\n", l.c_str());
  // records
  std::map<std::string, JValue> rec;
  for (const auto& l : env.logs) {
    const size_t p = l.find("@conformance ");
    if (p == std::string::npos) continue;
    const std::string rest = l.substr(p + 13);
    const size_t sp = rest.find(' ');
    if (sp == std::string::npos) continue;
    JValue v;
    if (parseJson(rest.substr(sp + 1), v)) rec[rest.substr(0, sp)] = v;
  }
  std::string detail;
  int bad = 0;
  if (const JValue* ex = spec.get("expect"))
    for (const auto& kv : ex->o) {
      const JValue* want = kv.second.get("value");
      if (!want) continue;
      auto it = rec.find(kv.first);
      // "value": "table" for T.type records is a type name, not a value; compare only when the record is a string too.
      if (it == rec.end()) { ++bad; if (detail.size() < 240) detail += " [" + kv.first + ": missing]"; continue; }
      if (!same(*want, it->second)) { ++bad; if (detail.size() < 240) detail += " [" + kv.first + ": want " + dump(*want) + " got " + dump(it->second) + "]"; }
    }
  const JValue* errs = spec.get("errors");
  const bool wantNoError = !errs || errs->a.empty();
  if (!started && wantNoError) { ++bad; detail += " [start: " + app.error().substr(0, 100) + "]"; }
  else if (started && app.failed() && wantNoError) { ++bad; detail += " [lua: " + app.error().substr(0, 100) + "]"; }
  return {bad ? "FAIL" : "ok", detail};
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) { fprintf(stderr, "usage: %s <conformance dir> [section...]\n", argv[0]); return 2; }
  const fs::path root = argv[1];
  std::set<std::string> only;
  for (int i = 2; i < argc; ++i) only.insert(argv[i]);
  std::map<std::string, std::array<int, 3>> sec;
  int total[3] = {0, 0, 0};
  std::vector<fs::path> dirs;
  for (const auto& e : fs::directory_iterator(root))
    if (e.is_directory()) dirs.push_back(e.path());
  std::sort(dirs.begin(), dirs.end());
  for (const auto& d : dirs) {
    const std::string name = d.filename().string();
    if (!only.empty() && !only.count(name)) continue;
    std::vector<fs::path> luas;
    for (const auto& e : fs::directory_iterator(d))
      if (e.path().extension() == ".lua" && fs::exists(e.path().parent_path() / (e.path().stem().string() + ".json"))) luas.push_back(e.path());
    std::sort(luas.begin(), luas.end());
    for (const auto& l : luas) {
      const Result r = runCheck(d, l, root / "conformance.lua");
      const int k = r.status == "ok" ? 0 : r.status == "FAIL" ? 1 : 2;
      ++sec[name][k];
      ++total[k];
      printf("%-8s %s/%s%s%s\n", r.status.c_str(), name.c_str(), l.stem().string().c_str(), r.detail.empty() ? "" : "  ", r.detail.c_str());
    }
  }
  printf("\n");
  for (const auto& kv : sec) printf("section %s: ok=%d FAIL=%d skipped=%d\n", kv.first.c_str(), kv.second[0], kv.second[1], kv.second[2]);
  printf("TOTAL ok=%d FAIL=%d skipped=%d\n", total[0], total[1], total[2]);
  return 0;
}
