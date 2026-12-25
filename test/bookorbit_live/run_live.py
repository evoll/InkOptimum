#!/usr/bin/env python3
"""Drives the firmware's BookOrbit protocol libraries (through harness.cpp) against a real BookOrbit server.

See README.md for how the server was set up. Use a throw-away server: the script creates and deletes bookmarks,
highlights and reading statistics of book 1.
"""
import argparse, hashlib, json, subprocess, sys, time, urllib.request, urllib.error, zipfile, tempfile, os

ap = argparse.ArgumentParser()
ap.add_argument("--harness", required=True)
ap.add_argument("--epub", required=True, help="the book file as it is in the server library (ids c1..c3.xhtml)")
ap.add_argument("--url", default="http://127.0.0.1:3999/api/v1")
ap.add_argument("--web-user", default="tester")
ap.add_argument("--web-password", default="Testpass1234")
ap.add_argument("--ko-user", default="reader")
ap.add_argument("--ko-password", default="readerpass")
ap.add_argument("--book", type=int, default=1)
a = ap.parse_args()

results = []
def check(name, ok, detail=""):
    results.append(ok)
    print(("PASS " if ok else "FAIL ") + name + ("" if ok else f"  -> {str(detail)[:600]}"))

def http(method, path, body=None, headers=None):
    data = body.encode() if isinstance(body, str) else (json.dumps(body).encode() if body is not None else None)
    req = urllib.request.Request(a.url + path, data=data, method=method, headers=headers or {})
    if data is not None:
        req.add_header("content-type", "application/json")
    try:
        with urllib.request.urlopen(req, timeout=30) as r:
            return r.status, r.read().decode()
    except urllib.error.HTTPError as e:
        return e.code, e.read().decode()

def lib(op, payload):
    p = subprocess.run([a.harness, op], input=json.dumps(payload).encode(), capture_output=True, check=True)
    return p.stdout.decode()

_, text = http("POST", "/auth/login", {"username": a.web_user, "password": a.web_password})
web = {"authorization": "Bearer " + json.loads(text)["accessToken"]}
ko = {"x-auth-user": a.ko_user, "x-auth-key": hashlib.md5(a.ko_password.encode()).hexdigest(),
      "accept": "application/vnd.koreader.v1+json"}
K = "/koreader"

# The partial MD5 of KOReader, as KOReaderDocumentId computes it.
raw = open(a.epub, "rb").read()
h = hashlib.md5()
for i in range(-1, 11):
    off = 0 if i < 0 else 1024 << (2 * i)
    if off >= len(raw):
        break
    h.update(raw[off:off + 1024])
doc = h.hexdigest()
tmp = tempfile.mkdtemp()
with zipfile.ZipFile(a.epub) as z:
    chapter = os.path.join(tmp, "c1.xhtml")
    open(chapter, "wb").write(z.read("OEBPS/c1.xhtml"))

now = int(time.time())
base = {"device": "inkopt-test-0001", "model": "InkOptimum test", "hash": doc, "now": now}
stamp = lambda t: json.loads(lib("identity", {"epoch": t, "pos": "", "datetime": ""}))["datetime"]
key = lambda dt, pos: json.loads(lib("identity", {"datetime": dt, "pos": pos, "epoch": 0}))["key"]

s, t = http("GET", K + "/users/auth", headers=ko)
check("auth", s == 200, t)
s, t = http("GET", K + "/plugin/version", headers=ko)
check("plugin version lists sidecarState", s == 200 and "sidecarState" in json.loads(t).get("capabilities", []), t)

# --- progress
pos = "/body/DocFragment[2]/body/p[5]/text().0"
s, t = http("PUT", K + "/syncs/progress", {"document": doc, "progress": pos, "percentage": 0.42,
            "device": "InkOptimum test", "device_id": "inkopt-test-0001"}, ko)
check("progress upload", s == 200, f"{s} {t}")
s, t = http("GET", K + f"/syncs/progress/{doc}?position_kinds=locator,percentage", headers=ko)
got = json.loads(t) if s == 200 else {}
check("progress download", got.get("percentage") == 0.42 and got.get("progress") == pos, f"{s} {t}")

# --- statistics
events = [{"start": now - 600 + i * 60, "secs": 45, "bp": 1000 + i * 100} for i in range(5)]
body = lib("stats", {**base, "events": events})
s, t = http("POST", K + "/plugin/page-stats", body, ko)
check("page-stats accepted", s in (200, 201), f"{s} {t} {body}")
s, t = http("POST", K + "/plugin/sweeps", lib("sweep", {**base, "uploaded": 5}), ko)
check("sweep accepted", s in (200, 201, 204), f"{s} {t}")

def exchange(kind, path, **extra):
    body = lib(kind, {**base, **extra})
    s, t = http("POST", K + path, body, ko)
    if s not in (200, 201):
        check(f"{kind} request", False, f"{s} {t} {body}")
        return None, t
    return json.loads(lib(kind + "-reply", {**base, "body": t})), t

def ack(kind, path, applied=(), deleted=()):
    body = lib(kind, {**base, "applied": list(applied), "deleted": list(deleted)})
    if not body:
        return
    s, t = http("POST", K + path, body, ko)
    check(f"{kind} accepted", s in (200, 201), f"{s} {t} {body}")

# --- bookmarks
def web_marks():
    s, t = http("GET", f"/books/{a.book}/bookmarks", headers=web)
    return json.loads(t)
for m in web_marks():
    http("DELETE", f"/books/{a.book}/bookmarks/{m['id']}", headers=web)
BM = "/plugin/bookmarks/exchange"
exchange("bookmarks", BM, sidecar="new", changes=[])
dt1 = stamp(now - 100)
p1 = "/body/DocFragment[1]/body/p[7]/text().0"
dt2 = stamp(now - 90)
p2 = "/body/DocFragment[3]/body/p[11]/text().0"
r, raw_reply = exchange("bookmarks", BM, changes=[{"datetime": dt1, "pos": p1, "chapter": "Chapter 1"},
                                                  {"datetime": dt2, "pos": p2, "chapter": "Chapter 3"}])
marks = web_marks()
check("device bookmarks appear on the web", len(marks) == 2, f"{marks} {raw_reply}")

s, t = http("POST", f"/books/{a.book}/bookmarks", {"cfi": "epubcfi(/6/4!/4/20/1:0)", "title": "from web"}, web)
check("web bookmark created", s in (200, 201), f"{s} {t}")
keys = [{"k": key(dt1, p1), "dt": dt1}, {"k": key(dt2, p2), "dt": dt2}]
r, raw_reply = exchange("bookmarks", BM, changes=[])
check("web bookmark is offered to the device", r and len(r["adds"]) == 1, raw_reply)
added = None
if r and r["adds"]:
    add = r["adds"][0]
    added = {"serverId": add["serverId"], "datetime": stamp(now - 50), "pos": add["pos"]}
    added["key"] = key(added["datetime"], added["pos"])
    check("web bookmark position is an xpointer in chapter 2", add["pos"].startswith("/body/DocFragment[2]"), add)
    ack("bookmarks-ack", BM + "-ack", applied=[added])
    r, raw_reply = exchange("bookmarks", BM, changes=[])
    check("acknowledged bookmark is not offered again", r and not r["adds"], raw_reply)

# deletion on the device
if added:
    remaining = [keys[1], {"k": added["key"], "dt": added["datetime"]}]
    r, raw_reply = exchange("bookmarks", BM, sidecar="known", changes=[], keys=remaining)
    marks = web_marks()
    check("a bookmark deleted on the device disappears on the web", len(marks) == 2, f"{marks} {raw_reply}")
    check("and it is not offered back", r and not r["adds"], raw_reply)
    # without a complete key list nothing may be deleted
    exchange("bookmarks", BM, changes=[])
    check("an incomplete exchange deletes nothing", len(web_marks()) == 2, web_marks())
    # deletion on the web
    target = [m for m in web_marks() if m.get("title") == "from web"]
    if target:
        http("DELETE", f"/books/{a.book}/bookmarks/{target[0]['id']}", headers=web)
        r, raw_reply = exchange("bookmarks", BM, changes=[])
        check("web deletion reaches the device",
              r and any(d["key"] == added["key"] for d in r["deletes"]), raw_reply)
        if r and r["deletes"]:
            ack("bookmarks-ack", BM + "-ack", deleted=[d["serverId"] for d in r["deletes"]])
    # deleting everything must work too
    exchange("bookmarks", BM, sidecar="known", changes=[], keys=[])
    check("deleting every bookmark on the device empties the web list", len(web_marks()) == 0, web_marks())

# --- highlights
def web_notes():
    s, t = http("GET", f"/books/{a.book}/annotations", headers=web)
    d = json.loads(t)
    return d if isinstance(d, list) else d.get("items", d)
for n in web_notes():
    http("DELETE", f"/books/{a.book}/annotations/{n['id']}", headers=web)
HL = "/plugin/annotations/exchange"
exchange("highlights", HL, sidecar="new", changes=[])
wanted = "Call me Ishmael. Some years ago"
res = json.loads(lib("resolve", {"file": chapter, "spine": 0, "fraction": 0.1, "text": wanted}))
check("resolver finds the text", res["ok"], res)
hdt = stamp(now - 80)
r, raw_reply = exchange("highlights", HL, changes=[{"datetime": hdt, "pos0": res["pos0"], "pos1": res["pos1"],
                                                    "text": res["text"], "chapter": "Chapter 1"}])
notes = web_notes()
check("device highlight appears on the web", len(notes) == 1 and notes[0].get("text") == res["text"],
      f"{notes} {raw_reply}")
check("the server could place it (has a CFI)", bool(notes) and str(notes[0].get("cfi", "")).startswith("epubcfi("),
      notes)

# a note and a colour added on the web to the highlight that came from the device
if notes:
    s, t = http("PATCH", f"/books/{a.book}/annotations/{notes[0]['id']}",
                {"note": "Заметка из веба\nвторая строка", "color": "#4ADE80"}, web)
    check("web note saved", s == 200, f"{s} {t}")
    r, raw_reply = exchange("highlights", HL, changes=[])
    ok = r and len(r["edits"]) == 1 and r["edits"][0]["note"].startswith("Заметка") and r["edits"][0]["key"] == key(hdt, res["pos0"])
    check("note arrives on the device as an edit with our identity", ok, raw_reply)
    if r and r["edits"]:
        e = r["edits"][0]
        check("colour arrives by name", e["color"] == "green", e["color"])
        ack("highlights-ack", HL + "-ack",
            applied=[{"serverId": e["serverId"], "version": e["version"], "datetimeUpdated": e["datetimeUpdated"]}])
        r, raw_reply = exchange("highlights", HL, changes=[])
        check("acknowledged edit is not offered again", r and not r["edits"] and not r["adds"], raw_reply)

# a highlight made on the web
cfi = "epubcfi(/6/2!/4/16,/1:0,/1:19)"
s, t = http("POST", f"/books/{a.book}/annotations",
            {"cfi": cfi, "text": "Chapter 1 paragraph", "color": "#38BDF8", "note": "веб-выделение"}, web)
check("web highlight created", s in (200, 201), f"{s} {t}")
r, raw_reply = exchange("highlights", HL, changes=[])
ok = r and len(r["adds"]) == 1
check("web highlight is offered with its note", ok and r["adds"][0]["note"] == "веб-выделение", raw_reply)
if ok:
    add = r["adds"][0]
    check("colour of a web highlight arrives by name", add["color"] == "blue", add["color"])
    check("web highlight position is an xpointer in chapter 1", add["pos0"].startswith("/body/DocFragment[1]"), add)
    ack("highlights-ack", HL + "-ack", applied=[{"serverId": add["serverId"], "version": add["version"]}])
    r, raw_reply = exchange("highlights", HL, changes=[])
    check("acknowledged highlight is not offered again", r and not r["adds"], raw_reply)
    target = [n for n in web_notes() if n.get("note") == "веб-выделение"]
    if target:
        http("DELETE", f"/books/{a.book}/annotations/{target[0]['id']}", headers=web)
        r, raw_reply = exchange("highlights", HL, changes=[])
        wanted_key = key(add["datetime"], add["pos0"])
        check("web deletion of a highlight reaches the device",
              r and any(d["key"] == wanted_key for d in r["deletes"]), raw_reply)
        if r and r["deletes"]:
            ack("highlights-ack", HL + "-ack", deleted=[d["serverId"] for d in r["deletes"]])

print(f"{sum(results)} passed, {len(results) - sum(results)} failed")
sys.exit(0 if all(results) else 1)
