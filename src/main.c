/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Knutwurst
 * Additional terms under section 7 of the GPL apply, see the NOTICE file.
 *
 * Updates the installed payloads through the Payload Manager's HTTP API and
 * exits. Never starts or stops anything.
 */
#include "au.h"
#include "http.h"
#include "platform.h"
#include "version.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#ifndef AU_DATA_DIR
#define AU_DATA_DIR "/data/ps5-plmgr-autoupdate"
#endif
#ifndef AU_START_DELAY_S
#define AU_START_DELAY_S 10
#endif
#ifndef AU_RETRY_S
#define AU_RETRY_S 5
#endif
#ifndef AU_BUSY_WAIT_S
#define AU_BUSY_WAIT_S 20
#endif
#define AU_INFO_TRIES 12
#define AU_BUSY_TRIES 5
#define AU_MAX_SOURCES 16
#define AU_LOG_ROTATE (64 * 1024)
#define AU_BUF (256 * 1024)

/* stays in the binary, so "strings" shows who wrote it and under which
 * license, same as the notice in the source files */
static const char au_legal[] __attribute__((used)) =
    "ps5-plmgr-autoupdate " AU_VERSION " | " AU_COPYRIGHT " | "
    "GPL-3.0-or-later with additional terms, see NOTICE | " AU_URL;

#define LOG_FILE  AU_DATA_DIR "/update.log"
#define LOG_OLD   AU_DATA_DIR "/update.log.old"
#define CONFIG_FILE AU_DATA_DIR "/config.txt"

static FILE *g_log;

static void
logf_(const char *fmt, ...) {
    char      line[512], ts[32];
    time_t    t = time(NULL);
    struct tm tm;
    va_list   ap;

    gmtime_r(&t, &tm);
    strftime(ts, sizeof(ts), "%Y-%m-%d %H:%M:%SZ", &tm);
    va_start(ap, fmt);
    vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    printf("%s %s\n", ts, line);
    if (g_log) {
        fprintf(g_log, "%s %s\n", ts, line);
        fflush(g_log);
    }
}

static void
open_log(void) {
    struct stat st;

    mkdir(AU_DATA_DIR, 0755);
    if (!stat(LOG_FILE, &st) && st.st_size > AU_LOG_ROTATE) {
        unlink(LOG_OLD);
        rename(LOG_FILE, LOG_OLD);
    }
    g_log = fopen(LOG_FILE, "a");
}

static const char CONFIG_TEMPLATE[] =
    "# ps5-plmgr-autoupdate configuration\n"
    "#\n"
    "# mode = all   update every installed payload (default)\n"
    "# mode = only  update only the ids listed under \"only\"\n"
    "#\n"
    "# \"skip\" ids are never updated, in both modes. Use catalog ids, for\n"
    "# example ftpsrv or nanodns. Separate ids with spaces or commas. The\n"
    "# keys may appear more than once.\n"
    "mode = all\n"
    "# skip = ftpsrv\n"
    "# only = ftpsrv nanodns\n";

static void
load_config(au_config *cfg) {
    static char text[16384];
    size_t      n;
    FILE       *f = fopen(CONFIG_FILE, "r");

    if (!f) {
        f = fopen(CONFIG_FILE, "w");
        if (f) {
            fputs(CONFIG_TEMPLATE, f);
            fclose(f);
        }
        au_parse_config(CONFIG_TEMPLATE, sizeof(CONFIG_TEMPLATE) - 1, cfg);
        return;
    }
    n = fread(text, 1, sizeof(text), f);
    fclose(f);
    au_parse_config(text, n, cfg);
    if (n == sizeof(text)) cfg->overflow = 1; /* file may continue */
}

/* 0 = reply with body, -1 = no usable reply */
static int
call(const char *method, const char *path, int timeout_s, char *buf,
     const char **body, size_t *blen, int *status) {
    return au_http(method, path, timeout_s, buf, AU_BUF, status, body, blen);
}

static char g_tried[AU_MAX_ITEMS * 2][AU_SLOT_MAX];
static int  g_ntried;

/* 1 if this slot was already tried in this run, or the table is full */
static int
mark_tried(const char *slot) {
    for (int i = 0; i < g_ntried; i++)
        if (!strcmp(g_tried[i], slot)) return 1;
    if (g_ntried >= (int)(sizeof(g_tried) / sizeof(*g_tried))) return 1;
    snprintf(g_tried[g_ntried++], AU_SLOT_MAX, "%s", slot);
    return 0;
}

static int
seen_source(char src[][AU_URL_MAX], int *nsrc, const char *url) {
    for (int i = 0; i < *nsrc; i++)
        if (!strcmp(src[i], url)) return 1;
    if (*nsrc < AU_MAX_SOURCES) {
        snprintf(src[*nsrc], AU_URL_MAX, "%s", url);
        (*nsrc)++;
    }
    return 0;
}

/* returns 1 updated, 0 nothing changed, -1 failed */
static int
update_slot(const au_item *item, const au_slot *s, char *buf, char *summary,
            size_t scap) {
    char enc[AU_SLOT_MAX * 3], path[AU_SLOT_MAX * 3 + 32];

    if (au_urlencode(s->slot, enc, sizeof(enc))) return -1;
    snprintf(path, sizeof(path), "api/v1/update?slot=%s", enc);

    for (int attempt = 1; attempt <= AU_BUSY_TRIES; attempt++) {
        const char *body;
        size_t      blen;
        int         status;
        au_update   up;
        char        err[AU_CODE_MAX];

        if (call("POST", path, 180, buf, &body, &blen, &status)) {
            logf_("%s: FAILED, no usable reply from the Payload Manager. The "
                  "update may still have finished, the next run checks again",
                  item->id);
            return -1;
        }
        if (!au_parse_update(body, blen, &up, err, sizeof(err))) {
            if (!up.updated) {
                logf_("%s: nothing to update (%s)", item->id, s->installed);
                return 0;
            }
            logf_("%s: updated %s -> %s", item->id,
                  up.previous[0] ? up.previous : s->installed,
                  up.version[0] ? up.version : s->latest);
            snprintf(summary + strlen(summary), scap - strlen(summary),
                     "%s%s", summary[0] ? ", " : "", item->id);
            return 1;
        }
        if (!strcmp(err, "busy") && attempt < AU_BUSY_TRIES) {
            logf_("%s: Payload Manager is busy, retry %d of %d in %d s",
                  item->id, attempt, AU_BUSY_TRIES - 1, AU_BUSY_WAIT_S);
            sleep(AU_BUSY_WAIT_S);
            continue;
        }
        logf_("%s: FAILED %s -> %s: %s (HTTP %d), skipped", item->id,
              s->installed, s->latest, err, status);
        return -1;
    }
    return -1;
}

int
main(void) {
    static au_config cfg;
    static char      buf[AU_BUF]; /* replies, one at a time */
    static char sources[AU_MAX_SOURCES][AU_URL_MAX];
    static au_item items[AU_MAX_ITEMS];
    au_slot        slots[AU_MAX_SLOTS];
    const char    *body;
    size_t         blen;
    int            status, nitems = 0, trunc = 0, nsrc = 0;
    int            updated = 0, failed = 0, enabled = 0, ok = 0;
    char           ver[32], summary[160] = "", msg[320];
    size_t         n;

    open_log();
    logf_("%s", au_legal);
    logf_("started");

    au_platform_set_name("plmgr-autoupdate");
    if (au_platform_other_running("plmgr-autoupdate")) {
        logf_("another instance is running, exiting");
        return 0;
    }

    snprintf(msg, sizeof(msg), "%s %s by %s\n%s", AU_NAME, AU_VERSION,
             AU_AUTHOR, AU_COPYRIGHT);
    au_platform_notify(msg);

    sleep(AU_START_DELAY_S);

    for (int i = 0; i < AU_INFO_TRIES && !ok; i++) {
        if (i) sleep(AU_RETRY_S);
        if (!call("GET", "api/v1/info", 10, buf, &body, &blen, &status) &&
            !au_parse_info(body, blen, &enabled, ver, sizeof(ver)))
            ok = 1;
    }
    if (!ok) {
        logf_("Payload Manager API not reachable on 127.0.0.1:%d, exiting",
              AU_PM_PORT);
        return 0;
    }
    if (!enabled) {
        logf_("the Payload API is turned off in the Payload Manager "
              "settings, exiting");
        return 0;
    }
    logf_("Payload Manager %s, API enabled", ver);

    load_config(&cfg);
    logf_("config %s: mode %s, %d skip, %d only%s", CONFIG_FILE,
          cfg.mode == AU_MODE_ALL ? "all" :
          cfg.mode == AU_MODE_ONLY ? "only" : "INVALID",
          cfg.nskip, cfg.nonly, cfg.ignored ? ", some lines ignored" : "");
    if (cfg.overflow) {
        logf_("the config has more than %d ids per list or is larger than %d "
              "bytes, nothing is updated until that is fixed, exiting",
              AU_MAX_SKIP, 16384);
        return 0;
    }
    if (cfg.mode == AU_MODE_INVALID) {
        logf_("mode must be \"all\" or \"only\", nothing is updated until "
              "that is fixed, exiting");
        return 0;
    }
    if (cfg.mode == AU_MODE_ONLY && !cfg.nonly)
        logf_("mode is only, but the only list is empty: nothing to update");

    if (call("GET", "list_payloads", 30, buf, &body, &blen, &status) ||
        status != 200 ||
        au_parse_installed(body, blen, items, AU_MAX_ITEMS, &nitems, &trunc)) {
        logf_("could not read the installed payloads, exiting");
        return 0;
    }
    if (trunc) logf_("more than %d payloads installed, the rest is ignored",
                     AU_MAX_ITEMS);

    /* the updater replaces its own stored file last, after everything else
     * is done. the running copy keeps running, the new one starts next time */
    for (int i = 0; i < nitems - 1; i++) {
        if (!strcmp(items[i].id, AU_SELF_ID)) {
            au_item self = items[i];
            memmove(&items[i], &items[i + 1],
                    (size_t)(nitems - 1 - i) * sizeof(items[0]));
            items[nitems - 1] = self;
            break;
        }
    }

    for (int i = 0; i < nitems; i++) {
        const au_item *it = &items[i];
        char           path[160], err[AU_CODE_MAX];
        int            nslots = 0, refresh;
        au_verdict     verdict;

        if (!strcmp(it->id, "pldmgr")) continue; /* never manageable */
        verdict = au_check_allowed(&cfg, it->id);
        if (verdict != AU_ALLOW) {
            logf_("%s: %s", it->id, verdict == AU_SKIPPED ?
                  "on the skip list" : "not on the only list");
            continue;
        }
        /* refresh=1 once per source: it only reloads the catalogs of the
         * copies asked about, and is rate-limited to once per 2 minutes */
        refresh = !seen_source(sources, &nsrc, it->source_url);
        snprintf(path, sizeof(path), "api/v1/status?id=%s%s", it->id,
                 refresh ? "&refresh=1" : "");
        err[0] = '\0';
        if (call("GET", path, refresh ? 120 : 30, buf, &body, &blen,
                 &status)) {
            logf_("%s: status failed (no reply), skipped", it->id);
            failed++;
            continue;
        }
        if (au_parse_status(body, blen, slots, AU_MAX_SLOTS, &nslots, err,
                            sizeof(err))) {
            logf_("%s: status failed (%s, HTTP %d), skipped", it->id, err,
                  status);
            failed++;
            continue;
        }
        for (int k = 0; k < nslots; k++) {
            const au_slot *s = &slots[k];
            int            r;

            if (!s->is_repo) continue; /* local copies have no catalog */
            if (s->stale) {
                logf_("%s: catalog could not be refreshed, no check possible",
                      it->id);
                failed++;
                continue;
            }
            if (!s->update_available) {
                logf_("%s: up to date (%s)", it->id, s->installed);
                continue;
            }
            if (!au_should_update(s)) {
                logf_("%s: update %s -> %s exists but cannot be installed (%s)",
                      it->id, s->installed, s->latest,
                      s->reason[0] ? s->reason : "not updatable");
                continue;
            }
            if (mark_tried(s->slot)) {
                logf_("%s: %s already handled in this run, skipped", it->id,
                      s->slot);
                continue;
            }
            r = update_slot(it, s, buf, summary, sizeof(summary));
            if (r > 0) updated++;
            else if (r < 0) failed++;
        }
    }

    logf_("done: %d updated, %d failed", updated, failed);
    if (updated)
        logf_("restart the console so the updated payloads start in their new "
              "versions");
    n = (size_t)snprintf(msg, sizeof(msg), "%s %s by %s\n", AU_NAME,
                         AU_VERSION, AU_AUTHOR);
    if (updated) {
        n += (size_t)snprintf(msg + n, sizeof(msg) - n, "Updated: %s\n",
                              summary);
        if (n >= sizeof(msg)) n = sizeof(msg) - 1;
        snprintf(msg + n, sizeof(msg) - n, "Restart the console to apply "
                 "the changes.");
        if (failed) {
            n = strlen(msg);
            snprintf(msg + n, sizeof(msg) - n, " %d failed, see update.log",
                     failed);
        }
    } else if (failed)
        snprintf(msg + n, sizeof(msg) - n, "Nothing updated, %d failed. See "
                 "update.log", failed);
    else
        snprintf(msg + n, sizeof(msg) - n, "Everything is up to date");
    au_platform_notify(msg);
    return 0;
}
