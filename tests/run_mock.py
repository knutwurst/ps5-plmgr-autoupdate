#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Runs the host build of the updater against a mock Payload Manager and
# checks which requests it sent and what it logged.
import json, os, shutil, subprocess, sys, threading
from http.server import BaseHTTPRequestHandler, HTTPServer
from urllib.parse import urlparse, parse_qs

PORT = 18084
SRC1 = "https://example.invalid/one.json"
SRC2 = "https://example.invalid/two.json"
ITEMS = [("alpha", SRC1), ("bravo", SRC1), ("charlie", SRC2), ("delta", SRC1),
         ("echo", SRC2), ("foxtrot", SRC1), ("ps5-plmgr-autoupdate", SRC1)]
STATE = {"charlie_busy": 1, "log": [], "bad": []}


def slot(i, inst, lat, upd=True, stale=False, kind="repo", updatable=True):
    s = {"slot": f"repo/{i}@abcd1234", "kind": kind, "installed_version": inst,
         "latest_version": lat, "update_available": upd, "updatable": updatable,
         "stale": stale}
    return s


STATUS = {
    "alpha": [slot("alpha", "v1", "v2")],
    "bravo": [slot("bravo", "v1", "v2")],            # on the skip list
    "charlie": [slot("charlie", "v1", "v2"),
                {"slot": "local/charlie", "kind": "local", "installed_version": "",
                 "update_available": False, "updatable": False, "reason": "local_slot"}],
    "delta": [slot("delta", "v1", None, upd=False, stale=True)],
    "echo": [slot("echo", "v1", "v2")],              # download fails
    "foxtrot": [slot("foxtrot", "v3", "v3", upd=False)],
}


class H(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.0"

    def log_message(self, *a):
        pass

    def send(self, code, obj):
        b = json.dumps(obj).encode()
        self.send_response(code)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(b)))
        self.end_headers()
        self.wfile.write(b)

    def do_GET(self):
        u = urlparse(self.path)
        q = parse_qs(u.query)
        STATE["log"].append(("GET", u.path, q))
        if u.path == "/api/v1/info":
            return self.send(200, {"ok": True, "version": "0.6.6", "api": 1, "enabled": True})
        if u.path == "/list_payloads":
            items = [{"slot": f"repo/{i}@abcd1234", "kind": "repo", "id": i, "source_url": s}
                     for i, s in ITEMS]
            items.append({"slot": "local/x", "kind": "local", "id": None})
            return self.send(200, {"self": {"id": "pldmgr"}, "items": items})
        if u.path == "/api/v1/status":
            i = q["id"][0]
            return self.send(200, {"ok": True, "id": i, "installed": True, "slots": STATUS[i]})
        self.send(404, {"ok": False, "error": "not_found"})

    def do_POST(self):
        u = urlparse(self.path)
        q = parse_qs(u.query)
        STATE["log"].append(("POST", u.path, q))
        if self.headers.get("X-PLDMGR-Request") != "1" or "Origin" in self.headers \
                or "Referer" in self.headers:
            STATE["bad"].append(self.path)
            return self.send(403, {"ok": False, "error": "forbidden"})
        s = q["slot"][0]
        if s.startswith("repo/charlie") and STATE["charlie_busy"]:
            STATE["charlie_busy"] -= 1
            return self.send(409, {"ok": False, "error": "busy"})
        if s.startswith("repo/echo"):
            return self.send(502, {"ok": False, "error": "download_failed"})
        i = s.split("/")[1].split("@")[0]
        self.send(200, {"ok": True, "updated": True, "slot": s,
                        "previous_version": "v1", "version": "v2"})


def main():
    srv = HTTPServer(("127.0.0.1", PORT), H)
    threading.Thread(target=srv.serve_forever, daemon=True).start()
    shutil.rmtree("build/data", ignore_errors=True)
    os.makedirs("build/data")
    open("build/data/skip.txt", "w").write("# test\nbravo\n")
    r = subprocess.run(["build/host_main"], capture_output=True, text=True, timeout=60)
    print(r.stdout)
    if r.stderr:
        print(r.stderr)
    fails = []

    def check(c, what):
        if not c:
            fails.append(what)

    check(r.returncode == 0, "exit code 0")
    posts = [(p[1], p[2]["slot"][0]) for p in STATE["log"] if p[0] == "POST"]
    got = [s for _, s in posts]
    check(got == ["repo/alpha@abcd1234", "repo/charlie@abcd1234", "repo/charlie@abcd1234",
                  "repo/echo@abcd1234"], f"POST sequence {got}")
    check(not STATE["bad"], f"POSTs without the header or with Origin: {STATE['bad']}")
    status = [(g[2]["id"][0], "refresh" in g[2]) for g in STATE["log"] if g[1] == "/api/v1/status"]
    check(status == [("alpha", True), ("charlie", True), ("delta", False), ("echo", False),
                     ("foxtrot", False)], f"status calls {status}")
    log = open("build/data/update.log").read()
    for needle in ["alpha: updated v1 -> v2", "charlie: Payload Manager is busy",
                   "charlie: updated v1 -> v2", "echo: FAILED v1 -> v2: download_failed",
                   "bravo: on the skip list", "delta: catalog could not be refreshed",
                   "done: 2 updated, 2 failed"]:
        check(needle in log, f"log has: {needle}")
    check("ps5-plmgr-autoupdate:" not in log, "did not touch itself")
    check("NOTIFY: Payload updates: 2 installed (alpha, charlie), 2 failed" in r.stdout, "notification")
    if fails:
        print("MOCK RUN FAILED:\n  " + "\n  ".join(fails))
        sys.exit(1)
    print("mock run ok")


main()
