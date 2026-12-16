#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Knutwurst
# Additional terms under section 7 of the GPL apply, see the NOTICE file.
# Runs the host build of the updater against a mock Payload Manager and
# checks which requests it sent and what it logged.
import json, os, shutil, subprocess, sys, threading
from http.server import BaseHTTPRequestHandler, HTTPServer
from urllib.parse import urlparse, parse_qs

PORT = 18084
SRC1 = "https://example.invalid/one.json"
SRC2 = "https://example.invalid/two.json"
ITEMS = [("ps5-plmgr-autoupdate", SRC1), ("alpha", SRC1), ("bravo", SRC1), ("charlie", SRC2), ("delta", SRC1),
         ("echo", SRC2), ("foxtrot", SRC1)]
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
    "ps5-plmgr-autoupdate": [slot("ps5-plmgr-autoupdate", "v1", "v2")],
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


def run(name, config, want_posts, want_status, want_log, want_notify=None,
        want_exit_quiet=False):
    STATE["log"].clear()
    STATE["bad"].clear()
    STATE["charlie_busy"] = 1
    shutil.rmtree("build/data", ignore_errors=True)
    os.makedirs("build/data")
    if config is not None:
        open("build/data/config.txt", "w").write(config)
    r = subprocess.run(["build/host_main"], capture_output=True, text=True, timeout=60)
    print(f"--- {name}\n{r.stdout}{r.stderr}")
    fails = []

    def check(c, what):
        if not c:
            fails.append(what)

    check(r.returncode == 0, "exit code 0")
    got = [p[2]["slot"][0] for p in STATE["log"] if p[0] == "POST"]
    check(got == [f"repo/{w}@abcd1234" for w in want_posts], f"POST sequence {got}")
    check(not STATE["bad"], f"POSTs without the header or with Origin: {STATE['bad']}")
    status = [g[2]["id"][0] for g in STATE["log"] if g[1] == "/api/v1/status"]
    check(status == want_status, f"status calls {status}")
    log = open("build/data/update.log").read()
    for needle in want_log:
        check(needle in log, f"log has: {needle}")
    if want_notify:
        check(want_notify in r.stdout, "notification")
        check("NOTIFY: Payload Updater 0.1.0 by Knutwurst\nCopyright (C) 2026 Knutwurst" in r.stdout, "startup popup")
    check(os.path.exists("build/data/config.txt"), "config.txt exists afterwards")
    return fails


def main():
    srv = HTTPServer(("127.0.0.1", PORT), H)
    threading.Thread(target=srv.serve_forever, daemon=True).start()
    fails = []
    me = "ps5-plmgr-autoupdate"
    all_status = ["alpha", "bravo", "charlie", "delta", "echo", "foxtrot", me]
    fails += run("skip list", "mode = all\nskip = bravo\n",
                 ["alpha", "charlie", "charlie", "echo", me],
                 ["alpha", "charlie", "delta", "echo", "foxtrot", me],
                 ["alpha: updated v1 -> v2", "charlie: Payload Manager is busy",
                  "charlie: updated v1 -> v2", "echo: FAILED v1 -> v2: download_failed",
                  "bravo: on the skip list", "delta: catalog could not be refreshed",
                  "ps5-plmgr-autoupdate: updated v1 -> v2", "done: 3 updated, 2 failed"],
                 "Updated: alpha, charlie, ps5-plmgr-autoupdate\nRestart the console to apply the changes. 2 failed, see update.log")
    # no config file: the default updates everything and writes the template
    fails += run("default, no config file", None,
                 ["alpha", "bravo", "charlie", "charlie", "echo", me], all_status,
                 ["config build/data/config.txt: mode all, 0 skip, 0 only",
                  "bravo: updated v1 -> v2", "done: 4 updated, 2 failed"])
    fails += run("only", "mode = only\nonly = bravo charlie\nskip = charlie\n",
                 ["bravo"], ["bravo"],
                 ["alpha: not on the only list", "charlie: on the skip list",
                  "bravo: updated v1 -> v2", "done: 1 updated, 0 failed"])
    fails += run("only, empty list", "mode = only\n", [], [],
                 ["the only list is empty", "done: 0 updated, 0 failed"],
                 "Everything is up to date")
    fails += run("invalid mode", "mode = onyl\n", [], [],
                 ["mode INVALID", "nothing is updated until that is fixed"])
    if fails:
        print("MOCK RUN FAILED:\n  " + "\n  ".join(fails))
        sys.exit(1)
    print("mock run ok")


main()
