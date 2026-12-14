/* twinport.h - TwinPort integration, single header, C99 and C++. MIT License.
 * Two controllers. One world.
 *
 * The TwinPort app writes twinport.cfg: which device drives which player.
 * Your game reads it (once a second is plenty) and may write twinport-live.txt,
 * so the app can show what the game really uses. Nothing else is shared.
 *
 *   #define TWINPORT_IMPLEMENTATION   // in exactly one C or C++ file
 *   #include "twinport.h"
 *
 * Paths are UTF-8. On Windows they are converted, so any folder name works.
 * Format and examples: INTEGRATION.md.
 */
#ifndef TWINPORT_H
#define TWINPORT_H

#ifdef __cplusplus
extern "C" {
#endif

#define TWINPORT_PLAYERS 4
#define TWINPORT_CONFIG_FILE "twinport.cfg"
#define TWINPORT_LIVE_FILE "twinport-live.txt"

/* Device values. Pad n (XInput user index 0-3) is TWINPORT_PAD0 + n. */
enum { TWINPORT_AUTO = -1, TWINPORT_NONE = 0, TWINPORT_KEYBOARD = 1, TWINPORT_PAD0 = 2, TWINPORT_LAST = 5 };

typedef struct twinport_config { int device[TWINPORT_PLAYERS]; } twinport_config;

/* Every player on TWINPORT_AUTO: what a game uses until the app saved a choice. */
void twinport_default(twinport_config *c);
/* 1 when the file was read and valid, else 0 and *out is left as it was. */
int twinport_read_config(const char *path, twinport_config *out);
/* Replaces the file atomically (a reader never sees half a file). 1 on success. */
int twinport_write_config(const char *path, const twinport_config *c);
/* Pad index 0-3 that drives `player`, or -1 (keyboard, none, or no free pad).
 * AUTO takes the first connected pad that no other player holds explicitly
 * and no lower player took automatically. connected[i] != 0 when pad i is plugged in. */
int twinport_pad_for(const twinport_config *c, int player, const int connected[4]);

/* Game side: what each player really uses right now (resolved devices) and the game's process id. */
int twinport_write_live(const char *path, unsigned long pid, const twinport_config *in_use);
int twinport_read_live(const char *path, unsigned long *pid, twinport_config *in_use);
/* Call when the game exits, so the app stops showing it as linked. */
void twinport_clear_live(const char *path);

#ifdef __cplusplus
}
#endif
#endif /* TWINPORT_H */

#ifdef TWINPORT_IMPLEMENTATION
#ifndef TWINPORT_IMPLEMENTED
#define TWINPORT_IMPLEMENTED
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

#ifdef __cplusplus
extern "C" {
#endif

#ifdef _WIN32
static int twinport__wide(const char *utf8, wchar_t *out, int n) {
    return MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8, -1, out, n) > 0;
}
#endif

static FILE *twinport__open(const char *path, int write) {
#ifdef _WIN32
    wchar_t w[1024];
    FILE *f = NULL;
    if (!twinport__wide(path, w, 1024) || _wfopen_s(&f, w, write ? L"wb" : L"rb")) return NULL;
    return f;
#else
    return fopen(path, write ? "wb" : "rb");
#endif
}

/* Reads "<header>\n<n numbers>" from a small file. 1 when all n numbers are there. */
static int twinport__read(const char *path, const char *header, long long *out, int n) {
    char text[512], *end;
    const char *p;
    size_t len, h = strlen(header);
    int i;
    FILE *f = twinport__open(path, 0);
    if (!f) return 0;
    len = fread(text, 1, sizeof text - 1, f);
    fclose(f);
    text[len] = 0;
    if (strncmp(text, header, h) || (text[h] != '\n' && text[h] != '\r')) return 0;
    for (p = text + h, i = 0; i < n; i++, p = end) {
        out[i] = strtoll(p, &end, 10);
        if (end == p) return 0;
    }
    return 1;
}

/* Writes path.tmp, then swaps it in. The reader may hold the file for an instant: retry briefly. */
static int twinport__write(const char *path, const char *text) {
    char tmp[1024];
    size_t len = strlen(text), n = strlen(path);
    int ok;
    FILE *f;
    if (n + 5 > sizeof tmp) return 0;
    memcpy(tmp, path, n);
    memcpy(tmp + n, ".tmp", 5);
    f = twinport__open(tmp, 1);
    if (!f) return 0;
    ok = fwrite(text, 1, len, f) == len;
    ok = fclose(f) == 0 && ok;
#ifdef _WIN32
    {
        wchar_t wt[1024], wp[1024];
        int k, moved = 0;
        if (!twinport__wide(tmp, wt, 1024) || !twinport__wide(path, wp, 1024)) return 0;
        for (k = 0; ok && !moved && k < 10; k++) {
            moved = MoveFileExW(wt, wp, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
            if (!moved) Sleep(20);
        }
        if (!moved) DeleteFileW(wt);
        return moved;
    }
#else
    if (ok && rename(tmp, path) == 0) return 1;
    remove(tmp);
    return 0;
#endif
}

static int twinport__valid(const long long *v, int n) {
    int i;
    for (i = 0; i < n; i++)
        if (v[i] < TWINPORT_AUTO || v[i] > TWINPORT_LAST) return 0;
    return 1;
}

void twinport_default(twinport_config *c) {
    int i;
    for (i = 0; i < TWINPORT_PLAYERS; i++) c->device[i] = TWINPORT_AUTO;
}

int twinport_read_config(const char *path, twinport_config *out) {
    long long v[TWINPORT_PLAYERS];
    int i;
    if (!twinport__read(path, "twinport-v1", v, TWINPORT_PLAYERS) || !twinport__valid(v, TWINPORT_PLAYERS)) return 0;
    for (i = 0; i < TWINPORT_PLAYERS; i++) out->device[i] = (int)v[i];
    return 1;
}

int twinport_write_config(const char *path, const twinport_config *c) {
    char text[96];
    long long v[TWINPORT_PLAYERS];
    int i;
    for (i = 0; i < TWINPORT_PLAYERS; i++) v[i] = c->device[i];
    if (!twinport__valid(v, TWINPORT_PLAYERS)) return 0;
    snprintf(text, sizeof text, "twinport-v1\n%d\n%d\n%d\n%d\n", c->device[0], c->device[1], c->device[2], c->device[3]);
    return twinport__write(path, text);
}

int twinport_pad_for(const twinport_config *c, int player, const int connected[4]) {
    int taken[4] = {0, 0, 0, 0}, i, d;
    if (player < 0 || player >= TWINPORT_PLAYERS) return -1;
    d = c->device[player];
    if (d >= TWINPORT_PAD0) return d - TWINPORT_PAD0;
    if (d != TWINPORT_AUTO) return -1;
    for (i = 0; i < TWINPORT_PLAYERS; i++)
        if (i != player && c->device[i] >= TWINPORT_PAD0) taken[c->device[i] - TWINPORT_PAD0] = 1;
    for (i = 0; i < player; i++)
        if (c->device[i] == TWINPORT_AUTO) {
            int s = twinport_pad_for(c, i, connected);
            if (s >= 0) taken[s] = 1;
        }
    for (i = 0; i < 4; i++)
        if (connected[i] && !taken[i]) return i;
    return -1;
}

int twinport_write_live(const char *path, unsigned long pid, const twinport_config *in_use) {
    char text[128];
    snprintf(text, sizeof text, "twinport-live-v1\n%lu\n%d\n%d\n%d\n%d\n", pid, in_use->device[0], in_use->device[1],
            in_use->device[2], in_use->device[3]);
    return twinport__write(path, text);
}

int twinport_read_live(const char *path, unsigned long *pid, twinport_config *in_use) {
    long long v[1 + TWINPORT_PLAYERS];
    int i;
    if (!twinport__read(path, "twinport-live-v1", v, 1 + TWINPORT_PLAYERS) || v[0] <= 0 ||
        !twinport__valid(v + 1, TWINPORT_PLAYERS))
        return 0;
    *pid = (unsigned long)v[0];
    for (i = 0; i < TWINPORT_PLAYERS; i++) in_use->device[i] = (int)v[1 + i];
    return 1;
}

void twinport_clear_live(const char *path) {
#ifdef _WIN32
    wchar_t w[1024];
    if (twinport__wide(path, w, 1024)) DeleteFileW(w);
#else
    remove(path);
#endif
}

#ifdef __cplusplus
}
#endif
#endif /* TWINPORT_IMPLEMENTED */
#endif /* TWINPORT_IMPLEMENTATION */
