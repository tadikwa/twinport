/* Unit tests for twinport.h. Usage: test_twinport <empty scratch folder>. Exit code 0 when all pass. */
#undef NDEBUG /* the checks below have side effects */
#define TWINPORT_IMPLEMENTATION
#include "../include/twinport.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static char g_dir[512];
static const char *at(const char *name) {
    static char path[1024];
    snprintf(path, sizeof path, "%s/%s", g_dir, name);
    return path;
}
static void put(const char *name, const char *text) {
    FILE *f = twinport__open(at(name), 1);
    assert(f);
    fputs(text, f);
    fclose(f);
}

int main(int argc, char **argv) {
    twinport_config c, d;
    unsigned long pid = 0;
    int none[4] = {0, 0, 0, 0}, one[4] = {1, 0, 0, 0}, two[4] = {1, 1, 0, 0}, gap[4] = {0, 1, 0, 1};
    assert(argc == 2);
    snprintf(g_dir, sizeof g_dir, "%s", argv[1]);

    /* defaults and auto resolution */
    twinport_default(&c);
    assert(c.device[0] == TWINPORT_AUTO && c.device[3] == TWINPORT_AUTO);
    assert(twinport_pad_for(&c, 0, none) == -1);
    assert(twinport_pad_for(&c, 0, one) == 0 && twinport_pad_for(&c, 1, one) == -1);
    assert(twinport_pad_for(&c, 0, two) == 0 && twinport_pad_for(&c, 1, two) == 1);
    assert(twinport_pad_for(&c, 0, gap) == 1 && twinport_pad_for(&c, 1, gap) == 3);
    /* an explicit pad stays reserved, even for a lower player on auto */
    c.device[1] = TWINPORT_PAD0 + 0;
    assert(twinport_pad_for(&c, 0, two) == 1 && twinport_pad_for(&c, 1, two) == 0);
    assert(twinport_pad_for(&c, 1, none) == 0); /* explicit, even unplugged: the app shows it as disconnected */
    c.device[0] = TWINPORT_KEYBOARD;
    assert(twinport_pad_for(&c, 0, two) == -1);
    assert(twinport_pad_for(&c, -1, two) == -1 && twinport_pad_for(&c, 4, two) == -1);

    /* config round trip, in a folder whose name is not ASCII */
    twinport_default(&c);
    c.device[0] = TWINPORT_PAD0 + 2;
    c.device[1] = TWINPORT_KEYBOARD;
    assert(twinport_write_config(at(TWINPORT_CONFIG_FILE), &c));
    twinport_default(&d);
    assert(twinport_read_config(at(TWINPORT_CONFIG_FILE), &d));
    assert(memcmp(&c, &d, sizeof c) == 0);
    assert(twinport_write_config(at("caf\xc3\xa9-\xe3\x81\x82.cfg"), &c)); /* "café-あ.cfg" */
    twinport_default(&d);
    assert(twinport_read_config(at("caf\xc3\xa9-\xe3\x81\x82.cfg"), &d) && d.device[0] == 4);
    /* overwriting an existing file works (atomic replace) */
    c.device[0] = TWINPORT_NONE;
    assert(twinport_write_config(at(TWINPORT_CONFIG_FILE), &c));
    assert(twinport_read_config(at(TWINPORT_CONFIG_FILE), &d) && d.device[0] == TWINPORT_NONE);

    /* invalid files leave the config untouched */
    twinport_default(&d);
    assert(!twinport_read_config(at("missing.cfg"), &d));
    put("bad1.cfg", "twinport-v1\n2\n3\n");                 /* too few */
    put("bad2.cfg", "twinport-v1\n2\n3\n9\n-1\n");          /* out of range */
    put("bad3.cfg", "twinport-v12\n2\n3\n-1\n-1\n");        /* other header */
    put("bad4.cfg", "");
    assert(!twinport_read_config(at("bad1.cfg"), &d) && !twinport_read_config(at("bad2.cfg"), &d));
    assert(!twinport_read_config(at("bad3.cfg"), &d) && !twinport_read_config(at("bad4.cfg"), &d));
    assert(d.device[0] == TWINPORT_AUTO);
    put("crlf.cfg", "twinport-v1\r\n3\r\n2\r\n-1\r\n-1\r\n"); /* edited by hand in Notepad */
    assert(twinport_read_config(at("crlf.cfg"), &d) && d.device[0] == 3 && d.device[1] == 2);
    d.device[2] = 7; /* never written */
    assert(!twinport_write_config(at("x.cfg"), &d));

    /* live file */
    c.device[0] = TWINPORT_PAD0 + 1;
    c.device[1] = TWINPORT_KEYBOARD;
    assert(twinport_write_live(at(TWINPORT_LIVE_FILE), 4294967292ul, &c));
    assert(twinport_read_live(at(TWINPORT_LIVE_FILE), &pid, &d));
    assert(pid == 4294967292ul && d.device[0] == 3 && d.device[1] == 1);
    put("live0.txt", "twinport-live-v1\n0\n2\n3\n0\n0\n"); /* no pid */
    assert(!twinport_read_live(at("live0.txt"), &pid, &d));
    put("live1.txt", "twinport-v1\n1\n2\n3\n0\n0\n");      /* a config is not a live file */
    assert(!twinport_read_live(at("live1.txt"), &pid, &d));
    twinport_clear_live(at(TWINPORT_LIVE_FILE));
    assert(!twinport_read_live(at(TWINPORT_LIVE_FILE), &pid, &d));

    puts("twinport.h: all tests passed");
    return 0;
}
