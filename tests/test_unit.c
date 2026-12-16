/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Knutwurst
 * Additional terms under section 7 of the GPL apply, see the NOTICE file.
 */
#include "au.h"
#include "json.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { fails++; \
    printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static char *
slurp(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb");
    char *b;

    if (!f) { printf("cannot open %s\n", path); exit(2); }
    fseek(f, 0, SEEK_END);
    *n = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    b = malloc(*n + 1);       /* exact size: ASan sees any overread */
    if (fread(b, 1, *n, f) != *n) exit(2);
    fclose(f);
    return b;
}

static void
test_fixtures(void) {
    size_t  n;
    char   *b;
    au_item items[AU_MAX_ITEMS];
    au_slot slots[AU_MAX_SLOTS];
    char    err[AU_CODE_MAX], ver[16];
    int     cnt, trunc, en;

    b = slurp("tests/fixtures/list_payloads.json", &n);
    CHECK(!au_parse_installed(b, n, items, AU_MAX_ITEMS, &cnt, &trunc));
    CHECK(cnt == 20 && !trunc); /* 22 items, 2 local without id */
    CHECK(!strcmp(items[0].id, "ps5-web-file-manager"));
    CHECK(strstr(items[cnt - 1].source_url, "kraken-mount"));
    free(b);

    b = slurp("tests/fixtures/status_kraken_local.json", &n);
    CHECK(!au_parse_status(b, n, slots, AU_MAX_SLOTS, &cnt, err, sizeof(err)));
    CHECK(cnt == 2 && slots[0].is_repo && !slots[1].is_repo);
    CHECK(!au_should_update(&slots[0]) && !au_should_update(&slots[1]));
    free(b);

    b = slurp("tests/fixtures/status_update.json", &n);
    CHECK(!au_parse_status(b, n, slots, AU_MAX_SLOTS, &cnt, err, sizeof(err)));
    CHECK(cnt == 1 && au_should_update(&slots[0]));
    CHECK(!strcmp(slots[0].installed, "v1.0.0-beta7"));
    slots[0].stale = 1;
    CHECK(!au_should_update(&slots[0]));
    slots[0].stale = 0; slots[0].updatable = 0;
    CHECK(!au_should_update(&slots[0]));
    free(b);

    b = slurp("tests/fixtures/info.json", &n);
    CHECK(!au_parse_info(b, n, &en, ver, sizeof(ver)) && en && !strcmp(ver, "0.6.6"));
    free(b);
}

static int
status_of(const char *s, char *err) {
    au_slot sl[2];
    int     c;
    return au_parse_status(s, strlen(s), sl, 2, &c, err, AU_CODE_MAX);
}

static void
test_errors(void) {
    char      err[AU_CODE_MAX];
    au_update up;
    int       en = 1;
    char      v[8];

    CHECK(status_of("{\"ok\":false,\"error\":\"api_disabled\",\"message\":\"x\"}", err) && !strcmp(err, "api_disabled"));
    CHECK(status_of("{\"ok\":false}", err) && !strcmp(err, "unknown_error"));
    CHECK(status_of("not json", err) && !strcmp(err, "bad_response"));
    CHECK(status_of("{\"ok\":true}", err) && !strcmp(err, "bad_response"));
    CHECK(status_of("{\"ok\":\"true\",\"slots\":[]}", err));
    CHECK(!status_of("{\"ok\":true,\"slots\":[]}", err));
    {   /* more slots than fit: refused. a repeated slot key counts once */
        const char *three = "{\"ok\":true,\"slots\":[{\"slot\":\"a\"},{\"slot\":\"b\"},{\"slot\":\"c\"}]}";
        const char *dups = "{\"ok\":true,\"slots\":[{\"slot\":\"a\"},{\"slot\":\"a\"},{\"slot\":\"b\"}]}";
        au_slot sl[2]; int c;
        CHECK(au_parse_status(three, strlen(three), sl, 2, &c, err, sizeof(err)) && !strcmp(err, "too_many_slots"));
        CHECK(!au_parse_status(dups, strlen(dups), sl, 2, &c, err, sizeof(err)) && c == 2);
    }
    /* a slot missing every optional field must not update */
    {
        au_slot sl[2]; int c;
        const char *s = "{\"ok\":true,\"slots\":[{\"slot\":\"repo/a@1\",\"kind\":\"repo\"}]}";
        CHECK(!au_parse_status(s, strlen(s), sl, 2, &c, err, sizeof(err)) && c == 1);
        CHECK(!au_should_update(&sl[0]));
    }
    CHECK(au_parse_update("{\"ok\":false,\"error\":\"busy\"}", 27, &up, err, sizeof(err)) && !strcmp(err, "busy"));
    {
        const char *s = "{\"ok\":true,\"updated\":true,\"slot\":\"repo/a@1\",\"previous_version\":\"v1\",\"version\":\"v2\"}";
        CHECK(!au_parse_update(s, strlen(s), &up, err, sizeof(err)) && up.updated && !strcmp(up.version, "v2"));
    }
    CHECK(au_parse_info("{\"ok\":true,\"version\":\"1\",\"api\":1,\"enabled\":false}", 49, &en, v, sizeof(v)) == 0 && en == 0);
    CHECK(au_parse_info("{}", 2, &en, v, sizeof(v)));
}

static void
test_slots_and_config(void) {
    char       enc[64];
    static au_config c;
    const char *t = "# comment\n  MODE = Only  # trailing\nskip = kstuff-ng, bad id\n"
                    "only=onionhen ftpsrv\r\nOnly: nope\nonly = ../x\nfoo = bar\n"
                    "skip = kstuff-ng last-no-newline";

    CHECK(au_slot_valid("repo/ftpsrv@e8cce5d1"));
    CHECK(!au_slot_valid("repo/a b") && !au_slot_valid("repo/a?x=1") && !au_slot_valid("") && !au_slot_valid("a\nb"));
    CHECK(!au_urlencode("repo/ftpsrv@e8cce5d1", enc, sizeof(enc)) && !strcmp(enc, "repo%2Fftpsrv%40e8cce5d1"));
    CHECK(au_urlencode("repo/ftpsrv@e8cce5d1", enc, 10));

    au_parse_config(t, strlen(t), &c);
    CHECK(c.mode == AU_MODE_ONLY);
    CHECK(c.nskip == 4 && !strcmp(c.skip[0], "kstuff-ng") && !strcmp(c.skip[1], "bad") && !strcmp(c.skip[2], "id") && !strcmp(c.skip[3], "last-no-newline"));
    CHECK(c.nonly == 2 && !strcmp(c.only[0], "onionhen") && !strcmp(c.only[1], "ftpsrv"));
    CHECK(c.ignored == 3); /* "Only: nope", "../x", "foo = bar" */
    CHECK(au_check_allowed(&c, "onionhen") == AU_ALLOW);
    CHECK(au_check_allowed(&c, "other") == AU_NOT_LISTED);
    CHECK(au_check_allowed(&c, "kstuff-ng") == AU_SKIPPED);

    au_parse_config("", strlen(""), &c);                       /* default: everything */
    CHECK(c.mode == AU_MODE_ALL && au_check_allowed(&c, "anything") == AU_ALLOW);
    au_parse_config("mode=all\nskip=a\nonly=b", strlen("mode=all\nskip=a\nonly=b"), &c);
    CHECK(au_check_allowed(&c, "a") == AU_SKIPPED && au_check_allowed(&c, "z") == AU_ALLOW);
    au_parse_config("mode = onyl\n", strlen("mode = onyl\n"), &c);
    CHECK(c.mode == AU_MODE_INVALID);
    au_parse_config("mode = only\n", strlen("mode = only\n"), &c);         /* empty only list */
    CHECK(c.mode == AU_MODE_ONLY && au_check_allowed(&c, "a") == AU_NOT_LISTED);
    au_parse_config("mode=all\nmode=only", strlen("mode=all\nmode=only"), &c);   /* last mode wins */
    CHECK(c.mode == AU_MODE_ONLY);
    {
        char many[4096]; size_t o = 0;
        o += (size_t)snprintf(many, sizeof(many), "skip =");
        for (int i = 0; i < 100; i++) o += (size_t)snprintf(many + o, sizeof(many) - o, " id%d", i);
        au_parse_config(many, o, &c);
        CHECK(c.nskip == AU_MAX_SKIP && c.ignored == 100 - AU_MAX_SKIP && c.overflow);
    }
}

static void
test_http(void) {
    int status; const char *body; size_t bl;
    const char *ok = "HTTP/1.0 200 OK\r\nContent-Length: 2\r\n\r\n{}";
    const char *ch = "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n2\r\n{}\r\n0\r\n\r\n";
    const char *cut = "HTTP/1.0 200 OK\r\nContent-Length: 50\r\n\r\n{}";

    CHECK(!au_http_split(ok, strlen(ok), &status, &body, &bl) && status == 200 && bl == 2 && !memcmp(body, "{}", 2));
    CHECK(au_http_split(ch, strlen(ch), &status, &body, &bl));
    CHECK(au_http_split(cut, strlen(cut), &status, &body, &bl));
    CHECK(au_http_split("HTTP/1.0 200", 12, &status, &body, &bl));
    CHECK(au_http_split("", 0, &status, &body, &bl));
    CHECK(au_http_split("HTTP/1.0 20", 11, &status, &body, &bl));
    CHECK(au_http_split("garbage garbage garbage", 23, &status, &body, &bl));
}

/* every prefix of every document, and byte-flipped copies, with exact-size
 * heap buffers so ASan flags any read past the end */
static void
fuzz_doc(const char *doc, size_t n) {
    au_item  items[AU_MAX_ITEMS];
    au_slot  sl[AU_MAX_SLOTS];
    au_update up;
    char     err[AU_CODE_MAX], ver[8];
    int      c, t, e;

    for (size_t len = 0; len <= n; len++) {
        char *b = malloc(len ? len : 1);
        memcpy(b, doc, len);
        au_parse_installed(b, len, items, AU_MAX_ITEMS, &c, &t);
        au_parse_status(b, len, sl, AU_MAX_SLOTS, &c, err, sizeof(err));
        au_parse_update(b, len, &up, err, sizeof(err));
        au_parse_info(b, len, &e, ver, sizeof(ver));
        { static au_config cf; au_parse_config(b, len, &cf); }
        free(b);
    }
    for (size_t i = 0; i < n; i++) {
        static const char junk[] = "\"\\{}[],:u0-\n\x01\xff";
        for (size_t j = 0; j < sizeof(junk); j++) {
            char *b = malloc(n);
            memcpy(b, doc, n);
            b[i] = junk[j];
            au_parse_installed(b, n, items, AU_MAX_ITEMS, &c, &t);
            au_parse_status(b, n, sl, AU_MAX_SLOTS, &c, err, sizeof(err));
            au_parse_update(b, n, &up, err, sizeof(err));
            free(b);
        }
    }
}

static void
test_robustness(void) {
    const char *docs[] = {
        "{\"ok\":true,\"updated\":true,\"slot\":\"repo/a@1\",\"previous_version\":\"v1\",\"version\":\"v2\"}",
        "{\"ok\":true,\"slots\":[{\"slot\":\"repo/a@1\",\"kind\":\"repo\",\"update_available\":true,\"updatable\":true,\"stale\":false,\"installed_version\":\"a\\u00e9\\n\"}]}",
        "{\"self\":{\"id\":\"pldmgr\"},\"items\":[{\"kind\":\"repo\",\"id\":\"x\",\"source_url\":\"u\"},{\"kind\":\"local\",\"id\":null}]}",
        "{\"ok\":true,\"version\":\"0.6.6\",\"api\":1,\"enabled\":true}",
    };
    size_t n;
    char  *b;
    char   deep[400], longstr[600];
    au_slot sl[2]; char err[AU_CODE_MAX]; int c;

    for (size_t i = 0; i < sizeof(docs) / sizeof(*docs); i++)
        fuzz_doc(docs[i], strlen(docs[i]));
    b = slurp("tests/fixtures/status_update.json", &n);
    fuzz_doc(b, n);
    free(b);

    /* nesting far past the depth limit must be rejected, not recurse */
    memset(deep, '[', sizeof(deep) - 1);
    deep[sizeof(deep) - 1] = '\0';
    CHECK(status_of(deep, err));
    /* overlong strings are refused, not truncated */
    memset(longstr, 'a', sizeof(longstr));
    memcpy(longstr, "{\"ok\":true,\"slots\":[{\"slot\":\"", 29);
    memcpy(longstr + 560, "\"}]}", 4);
    longstr[564] = '\0';
    CHECK(!au_parse_status(longstr, 564, sl, 2, &c, err, sizeof(err)) && c == 0);
}

int
main(void) {
    test_fixtures();
    test_errors();
    test_slots_and_config();
    test_http();
    test_robustness();
    printf("%d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
